// Ordinary input goes straight to ordinary fields. Before replacing, verify the
// exact contiguous suffix at an unselected caret in the same input context.
// INVARIANT: Automatic terminal detection cannot rewrite or submit input.
// The explicit one-phrase shortcut uses Fcitx composition in the terminal.
#include "policy.h"
#include "routes.h"
#include <algorithm>
#include <fcitx-utils/event.h>
#include <fcitx-utils/misc.h>
#include <fcitx-utils/unixfd.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <string_view>
#include <sys/inotify.h>
#include <unistd.h>
using namespace fcitx;
// An unarmed agent window keeps numeric evidence only. The two preceding
// symbol indices select the next trigram. No terminal draft is retrieved.
struct Evidence {
  int strong = 0, total = 0, letters = 0, len = 0, word = 0, ctx = 0;
  bool push(char32_t c) {
    if (c == ' ') {
      if (word <= 0 && len) {
        *this = {};
        return false;
      }
      if (word >= 36 && len >= 2)
        strong++;
      ctx = len = word = 0;
    } else {
      const auto slot = ctx * 30 + il.find(c) + 1;
      ctx = slot % 900;
      const int value = scores[slot] - 127;
      word += value;
      total += value;
      len++;
      letters++;
    }
    return strong + (word >= 36 && len >= 2) >= 2 && total >= 240 &&
           letters >= 7;
  }
};
struct Phrase : InputContextProperty {
  std::u32string pending;
  Evidence evidence;
  bool tracking = false;
  bool armed = false;
  bool composing = false;
  bool bridge = false;
  routes::Id from, to;
  routes::Stream stream;
  size_t waitingAt = std::string_view::npos;
  uint64_t deadline = 0, revision = 0;
  Policy detection;
  std::unique_ptr<EventSourceTime> timer;
  std::unique_ptr<EventSource> resume;
  void clear() {
    pending.clear();
    from = to = {};
    stream.clear();
    waitingAt = std::string_view::npos;
    tracking = false;
    evidence = {};
    composing = armed = bridge = false;
    deadline = 0;
    if (timer)
      timer->setEnabled(false);
    if (resume)
      resume->setEnabled(false);
  }
  std::string text(bool convert,
                   size_t length = std::u32string_view::npos) const {
    std::string result;
    for (auto c : std::u32string_view(pending).substr(0, length)) {
      if (convert && c != U' ') {
        const auto index = routes::chars(from).find(c);
        if (index == routes::Id::npos)
          return {};
        c = routes::chars(to)[index];
      }
      result += Key::keySymToUTF8(Key::keySymFromUnicode(c));
    }
    return result;
  }
  // Preserve an ambiguous opening until the next complete word decides
  // whether it belongs to the conversion. Never reach outside this run.
  bool ready(size_t &skip) const {
    Evidence review;
    std::u32string_view run(pending);
    size_t start = 0;
    bool likely = false;
    bool afterOpening = false;
    int beforeLast = 0;
    for (size_t i = 0; i < run.size(); ++i) {
      if (run[i] == ' ' && i == skip)
        ++skip;
      if (run[i] == ' ' && i > start) {
        auto word = run.substr(start, i - start);
        bool first = start == skip;
        // Mirror Pilot.phraseScore, in twelfths. A weak ending can keep
        // the range intact but cannot count as the second strong word.
        if (afterOpening && word.size() >= 4 && review.word <= 0 &&
            review.word >= -36 && beforeLast >= 24) {
          review.total += 24 - review.word;
          review.word = 24;
        }
        afterOpening = first && review.word >= 144;
        bool drop =
            (first && std::ranges::find(protect, word) != std::end(protect)) ||
            (review.word <= 0 &&
             std::ranges::find(soft, word) == std::end(soft));
        if (first || review.word <= 0) {
          auto next = run.find_first_not_of(U' ', i + 1);
          auto after = run.find(U' ', next);
          for (const auto &pair : links) {
            if (pair[0] != word)
              continue;
            if (after == run.npos)
              return false;
            drop = pair[1] != run.substr(next, after - next);
            if (!drop)
              break;
          }
        }
        if (drop) {
          skip = i + 1;
          review = {};
        }
      }
      if (run[i] == ' ')
        start = i + 1;
      beforeLast = review.word;
      likely = review.push(run[i]);
    }
    return likely;
  }
};
class Pilot final : public AddonInstance {
  Instance *instance;
  // Watch the directory because the widget saves by atomic rename. Cached
  // settings only gate detection. Always re-read before an edit or switch.
  UnixFD changes;
  std::unique_ptr<EventSourceIO> watch;
  Policy::Settings settings;
  bool watching = false;
  uint64_t revision = 1;
  void watchSettings() {
    const auto path = Policy::directory();
    if (path.empty())
      return;
    changes.give(inotify_init1(IN_NONBLOCK | IN_CLOEXEC));
    if (!changes.isValid() ||
        inotify_add_watch(changes.fd(), path.c_str(),
                          IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM |
                              IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF) < 0)
      return;
    watch = instance->eventLoop().addIOEvent(
        changes.fd(), IOEventFlag::In,
        [this](EventSourceIO *, int fd, IOEventFlags) {
          alignas(inotify_event) char buffer[4096];
          bool reload = false;
          ssize_t count;
          while ((count = read(fd, buffer, sizeof buffer)) > 0) {
            for (ssize_t pos = 0; pos < count;) {
              auto e = reinterpret_cast<const inotify_event *>(buffer + pos);
              if (e->mask & (IN_IGNORED | IN_MOVE_SELF | IN_DELETE_SELF))
                watching = false;
              if ((e->mask & IN_Q_OVERFLOW) ||
                  (e->len && std::string_view(e->name) == "autopilot.json"))
                reload = true;
              pos += sizeof(*e) + e->len;
            }
          }
          if (reload) {
            settings = Policy::load();
            ++revision;
          }
          return true;
        });
    settings = Policy::load();
    watching = bool(watch);
  }
  SimpleInputContextPropertyFactory<Phrase> property;
  std::vector<std::unique_ptr<HandlerTableEntry<EventHandler>>> handlers;
  static bool supported(InputContext *ic) {
    auto flags = ic->capabilityFlags();
    using F = CapabilityFlag;
    constexpr CapabilityFlags skip = {F::PasswordOrSensitive,
                                      F::Disable,
                                      F::Url,
                                      F::Email,
                                      F::Number,
                                      F::Digit,
                                      F::Dialable};
    return ic->hasFocus() && flags.testAny(F::Preedit) && !flags.testAny(skip);
  }
  static void show(InputContext *ic, const std::string &text) {
    Text t(text);
    t.setCursor(text.size());
    ic->inputPanel().setClientPreedit(t);
    ic->updatePreedit();
  }
  static std::string_view beforeCursor(const SurroundingText &field) {
    if (!field.isValid() || field.anchor() != field.cursor() || !field.cursor())
      return {};
    const auto &content = field.text();
    const auto size = utf8::lengthValidated(content);
    if (size == utf8::INVALID_LENGTH || size < field.cursor())
      return {};
    auto end = utf8::ncharByteLength(content.begin(), field.cursor());
    return std::string_view(content).substr(0, end);
  }

  static void finish(InputContext *ic, Phrase *p, bool keep) {
    if (!p->composing) {
      p->clear();
      return;
    }
    auto text = p->text(false);
    p->clear();
    if (text.empty())
      return;
    show(ic, "");
    if (keep && supported(ic))
      ic->commitString(text);
  }
  void expire(InputContext *ic, Phrase *p, uint64_t usec) {
    // Keep an earlier wakeup instead of reprogramming the timer on every key.
    auto deadline = now(CLOCK_MONOTONIC) + usec;
    auto previous = p->deadline;
    p->deadline = deadline;
    if (previous && previous <= deadline)
      return;
    if (!p->timer)
      p->timer = instance->eventLoop().addTimeEvent(
          CLOCK_MONOTONIC, deadline, 1000,
          [ic, p](EventSourceTime *event, uint64_t) {
            if (now(CLOCK_MONOTONIC) < p->deadline) {
              event->setTime(p->deadline);
              event->setOneShot();
            } else
              finish(ic, p, true);
            return true;
          });
    else
      p->timer->setTime(deadline);
    p->timer->setOneShot();
  }
  static bool helperPresent() {
    return access((std::string(root) + "/scripts/layout").c_str(), X_OK) == 0;
  }
  static void switchLayout(const Policy &policy, routes::Id from,
                           routes::Id to) {
    startProcess({"/usr/bin/timeout", "1",
                  std::string(root) + "/scripts/layout", std::string(to),
                  std::string(from)});
    if (policy.sound)
      startProcess({"/usr/bin/timeout", "1", "/usr/bin/pw-play",
                    std::string(root) + "/assets/chirp.wav"});
  }
  void apply(InputContext *ic, Phrase *p, const Policy &policy, int previous) {
    const auto from = p->from, to = p->to;
    const auto text = p->text(true);
    const bool composing = p->composing;
    p->clear();
    p->from = from;
    p->to = to;
    p->bridge = true;
    expire(ic, p, 500000);
    if (composing)
      show(ic, "");
    else
      ic->deleteSurroundingText(-previous, previous);
    ic->commitString(text);
    switchLayout(policy, from, to);
  }

  // A batch of key events can outrun Electron's surrounding-text updates.
  // Never hold a key. Wait for the editor to confirm the entire suffix at
  // the original offset, or abandon the correction on any disagreement.
  void updated(InputContext *ic) {
    auto p = ic->propertyFor(&property);
    if (!p || p->waitingAt == std::string_view::npos)
      return;
    const auto before = beforeCursor(ic->surroundingText());
    if (!supported(ic) || !ic->inputPanel().clientPreedit().empty() ||
        !ic->capabilityFlags().testAny(CapabilityFlag::SurroundingText) ||
        now(CLOCK_MONOTONIC) >= p->deadline || before.size() <= p->waitingAt ||
        !routes::prose(before.substr(0, p->waitingAt))) {
      p->clear();
      return;
    }
    const auto observed = before.substr(p->waitingAt);
    const auto raw = p->text(false);
    if (!raw.starts_with(observed)) {
      p->clear();
      return;
    }
    if (observed != raw)
      return;
    const auto policy = Policy::read(ic->program());
    if (!policy.allowed || !policy.includes(p->from) ||
        !policy.includes(p->to) || !helperPresent() ||
        !Policy::compatible(p->from, p->to)) {
      p->clear();
      return;
    }
    apply(ic, p, policy, p->pending.size());
  }
  void agent(InputContext *ic, Phrase *p, const Key &key) {
    if (key.states().testAny(KeyState::SimpleMask)) {
      p->clear();
      return;
    }
    const char32_t c = Key::keySymToUnicode(key.sym());
    if (il.find(c) == il.npos && c != ' ') {
      p->clear();
      return;
    }
    if (!p->tracking) {
      if (c < 0x5d0 && key.code() != 24 && key.code() != 25)
        return;
      auto policy = watching ? p->detection : Policy::read(ic->program());
      if (!policy.allowed || !policy.includes("il") || !policy.includes("us") ||
          !instance->inputMethod(ic).starts_with("keyboard-"))
        return;
      p->tracking = true;
    }
    if (p->evidence.push(c)) {
      p->clear();
      auto policy = Policy::read(ic->program());
      if (policy.allowed && policy.includes("il") && policy.includes("us") &&
          helperPresent() && Policy::compatible("il", "us"))
        startProcess({"/usr/bin/timeout", "1",
                      std::string(root) + "/scripts/codex-switch",
                      policy.sound ? "sound" : "quiet"});
    } else if (p->evidence.letters >= 48 || !p->evidence.letters)
      p->clear();
    else
      expire(ic, p, 1600000);
  }
  void key(KeyEvent &e) {
    auto ic = e.inputContext();
    if (e.isRelease() || !supported(ic))
      return;
    auto p = ic->propertyFor(&property);
    const auto k = e.key();
    if (k.isModifier())
      return;
    const bool terminal =
        ic->capabilityFlags().testAny(CapabilityFlag::Terminal) ||
        ic->program() == "org.omarchy.agent" || ic->program() == "foot";
    if (watching) {
      // The app ID is fixed for the lifetime of this Fcitx context.
      if (p->revision != revision) {
        if (!p->composing)
          p->clear();
        p->detection = Policy::lookup(settings, ic->program());
        p->revision = revision;
      }
      if (!p->detection.allowed && !p->composing)
        return;
    }
    const auto mods = k.states() & KeyState::SimpleMask;
    const bool hotkey =
        terminal && mods == KeyState::Ctrl_Alt &&
        (k.sym() == FcitxKey_i || k.sym() == FcitxKey_I || k.code() == 31 ||
         Key::keySymToUnicode(k.sym()) == U'ן');
    if (terminal && !p->armed && !p->bridge && !hotkey) {
      if (ic->program() == "org.omarchy.agent")
        agent(ic, p, k);
      return;
    }
    if (hotkey) {
      auto policy = Policy::read(ic->program());
      if (!policy.allowed || !policy.includes("il") || !policy.includes("us") ||
          !instance->inputMethod(ic).starts_with("keyboard-"))
        return;
      e.filterAndAccept();
      if (p->armed) {
        finish(ic, p, true);
        return;
      }
      p->clear();
      p->armed = true;
      expire(ic, p, 5000000);
      return;
    }
    const char32_t c = Key::keySymToUnicode(k.sym());
    auto script = routes::script(c);
    if (p->bridge) {
      if (c == ' ' && !mods)
        return;
      const auto index = routes::chars(p->from).find(c);
      // Only bridge known old-layout characters. Punctuation can already
      // belong to the new layout, so check its physical key as well.
      const bool oldKey =
          script == p->from ||
          (p->from == "il" &&
           ((c == U'/' && k.code() != 61) || (c == U'\'' && k.code() != 48) ||
            (c == U',' && k.code() == 48))) ||
          (p->from == "us" &&
           ((c == U',' && k.code() == 59) || (c == U'.' && k.code() == 60) ||
            (c == U';' && k.code() == 47)));
      if (!mods && oldKey && index != routes::Id::npos) {
        e.filterAndAccept();
        ic->commitString(Key::keySymToUTF8(
            Key::keySymFromUnicode(routes::chars(p->to)[index])));
        return;
      }
      p->clear();
      return;
    }
    if (!terminal && !script.empty() && script != p->from &&
        !p->pending.empty())
      p->clear();
    if (p->pending.empty()) {
      if (script.empty()) {
        if ((c == U'/' && k.code() == 24) || (c == U'\'' && k.code() == 25))
          script = "il";
        else if (c == U',' || c == U'.' || c == U';' || c == U'[' ||
                 c == U']' || c == U'\'' || c == U'`')
          script = "us";
      }
      if (mods || script.empty() || (terminal && script != "il")) {
        p->clear();
        return;
      }
      if (!ic->inputPanel().clientPreedit().empty() ||
          !instance->inputMethod(ic).starts_with("keyboard-") ||
          (script != "il" &&
           !ic->capabilityFlags().testAny(CapabilityFlag::SurroundingText))) {
        p->clear();
        return;
      }
      const auto policy = watching ? p->detection : Policy::read(ic->program());
      if (!policy.allowed || !policy.includes(script)) {
        p->clear();
        return;
      }
      p->from = script;
    }
    const bool mapped = routes::chars(p->from).find(c) != routes::Id::npos;
    if (!mods && (mapped || c == ' ')) {
      if (p->waitingAt != std::string_view::npos) {
        if (p->pending.size() < 48 && now(CLOCK_MONOTONIC) < p->deadline) {
          p->pending += c;
          expire(ic, p, 500000);
        } else
          p->clear();
        return;
      }
      p->pending += c;
      p->composing = terminal;
      if (terminal)
        e.filterAndAccept();
      size_t skip = 0;
      const auto match = terminal ? routes::Id{} : p->stream.push(c, p->from);
      const bool originalPair = p->from == "il" && match != "ru";
      bool ready = false;
      if (originalPair) {
        p->to = "us";
        if (c != ' ' && il.find(c) == il.npos) {
          finish(ic, p, true);
          return;
        }
        if (p->stream.previous != "ru")
          ready = p->ready(skip);
      } else if (!match.empty()) {
        p->to = match;
        const size_t span = p->stream.span + p->stream.length;
        if (span <= p->pending.size()) {
          skip = p->pending.size() - span;
          ready = true;
        }
      }
      if (skip == p->pending.size()) {
        finish(ic, p, true);
        return;
      }
      if (skip) {
        if (terminal) {
          show(ic, "");
          ic->commitString(p->text(false, skip));
        }
        p->pending.erase(0, skip);
      }
      if (ready) {
        auto policy = Policy::read(ic->program());
        const auto from = p->from, to = p->to;
        if (!policy.allowed || !policy.includes(from) || !policy.includes(to) ||
            !helperPresent() || !Policy::compatible(from, to)) {
          finish(ic, p, true);
          return;
        }
        int previous = p->pending.size() - 1;
        if (!terminal) {
          if (!ic->capabilityFlags().testAny(CapabilityFlag::SurroundingText) ||
              !ic->surroundingText().isValid()) {
            // No dependable edit range. Preserve the draft and switch only.
            p->clear();
            if (originalPair)
              switchLayout(policy, from, to);
            return;
          }
          const auto before = beforeCursor(ic->surroundingText());
          const auto expected = p->text(false, previous);
          if (!before.ends_with(expected)) {
            if (!originalPair)
              p->waitingAt = routes::lagStart(before, expected);
            if (p->waitingAt != std::string_view::npos)
              expire(ic, p, 500000);
            else
              p->clear();
            return;
          }
          if (!originalPair && !routes::prose(before.substr(
                                   0, before.size() - expected.size()))) {
            p->clear();
            return;
          }
          e.filterAndAccept();
        }
        apply(ic, p, policy, previous);
      } else if (p->pending.size() >= 48)
        finish(ic, p, true);
      else {
        if (terminal)
          show(ic, p->text(false));
        // Committed app text can wait as long as the panel. A terminal
        // preedit must still flush promptly so it never delays a command.
        expire(ic, p, terminal ? 1600000 : 5000000);
      }
      return;
    }
    if (!terminal) {
      p->clear();
      return;
    }
    if (!mods && k.sym() == FcitxKey_BackSpace) {
      e.filterAndAccept();
      p->pending.pop_back();
      show(ic, p->text(false));
      if (p->pending.empty())
        p->clear();
      return;
    }
    bool cancel = k.sym() == FcitxKey_Escape;
    if (cancel || k.sym() == FcitxKey_Return || k.sym() == FcitxKey_KP_Enter)
      e.filterAndAccept();
    finish(ic, p, !cancel);
  }

public:
  explicit Pilot(Instance *i) : instance(i) {
    watchSettings();
    i->inputContextManager().registerProperty("autopilot", &property);
    handlers.push_back(i->watchEvent<EventType::InputContextKeyEvent>(
        EventWatcherPhase::PreInputMethod,
        [this](KeyEvent &event) { key(event); }));
    handlers.push_back(
        i->watchEvent<EventType::InputContextSurroundingTextUpdated>(
            EventWatcherPhase::PostInputMethod,
            [this](SurroundingTextUpdatedEvent &event) {
              auto ic = event.inputContext();
              auto p = ic->propertyFor(&property);
              if (!p || p->waitingAt == std::string_view::npos)
                return;
              // Wayland delivers surrounding text before the corresponding
              // done event. Commit on the next loop with its updated serial.
              if (!p->resume)
                p->resume = instance->eventLoop().addDeferEvent(
                    [this, ic](EventSource *) {
                      updated(ic);
                      return true;
                    });
              p->resume->setOneShot();
            }));
    for (auto type :
         {EventType::InputContextFocusOut, EventType::InputContextReset,
          EventType::InputContextCapabilityAboutToChange,
          EventType::InputContextSwitchInputMethod})
      handlers.push_back(i->watchEvent(
          type, EventWatcherPhase::PreInputMethod, [this](Event &event) {
            auto ic = static_cast<InputContextEvent &>(event).inputContext();
            auto p = ic->propertyFor(&property);
            if (p &&
                (p->armed || p->tracking || p->bridge || !p->pending.empty()))
              finish(ic, p, false);
          }));
  }
};
class Factory : public AddonFactory {
  AddonInstance *create(AddonManager *m) override {
    return new Pilot(m->instance());
  }
};
FCITX_ADDON_FACTORY_V2(autopilot, Factory)
