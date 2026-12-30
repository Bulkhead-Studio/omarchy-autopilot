// Test the generated C++ profiles, independently of the compositor.
#include "../ime/routes.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <random>

using namespace routes;
static Id detect(std::u32string_view text, Id source) {
  Stream stream;
  for (auto c : text) {
    auto hit = stream.push(c, source);
    if (!hit.empty())
      return hit;
  }
  return {};
}

static void measure() {
  // Isolate detector work from the compositor, text field and configuration.
  // Aggregate over batches to avoid timing each keystroke separately.
  using namespace std::chrono;
  constexpr std::u32string_view sample = U"hello world this is a message about "
                                         U"keyboard layouts and normal typing ";
  long long times[301]{};
  size_t hits = 0;
  for (auto &ns : times) {
    Stream stream;
    const auto start = steady_clock::now();
    for (int i = 0; i < 100; i++)
      for (auto c : sample)
        hits += !stream.push(c, "us").empty();
    ns = duration_cast<nanoseconds>(steady_clock::now() - start).count() /
         (sample.size() * 100);
  }
  std::ranges::sort(times);
  assert(!hits);
  std::cout << "Native word detector (ns/key, batch means): median "
            << times[150] << ", p95 " << times[285] << ", " << sizeof(Stream)
            << " bytes per stream\n";
}

int main() {
  assert(language("go").empty() && language("here").empty() &&
         language("aku").empty());
  assert(detect(U"akuo guko", "us") == "il");
  assert(detect(U",usv rcv", "us") == "il");
  assert(detect(U"ghbdtn vbh", "us") == "ru");
  assert(detect(U"руддщ цщкдв", "ru") == "us");
  assert(detect(U"флгщ пглщ", "ru") == "il");
  assert(detect(U"עינגאמ הני", "il") == "ru");
  assert(detect(U"יקךךם 'םרךג", "il") == "us");
  assert(detect(U"tbh tuvc", "us") == "il");
  assert(detect(U"tbh this looks good", "us").empty());
  assert(detect(U"tbh thi", "us").empty());
  assert(detect(U"tbh thi ", "us") == "il");
  assert(detect(U"hello world", "us").empty());
  assert(detect(U"привет мир", "ru").empty());
  assert(detect(U"שלום עולם", "il").empty());
  assert(detect(U"ghbdtn guko", "us").empty());
  assert(detect(U"akuo xx guko", "us").empty());
  assert(detect(U"akuo", "us").empty());
  assert(detect(U"akuo   guko", "us") == "il");
  assert(detect(U"akuo ф guko", "us").empty());
  assert(!prose("git checkout ") && !prose("https://") && !prose("var x = "));
  assert(prose("hello world ") && prose("git checkout\nhello "));
  for (auto &profile : profiles) {
    assert(chars(profile.id).size() == chars("us").size());
    for (auto c : profile.chars)
      assert(chars(profile.id).find(c) == chars(profile.id).rfind(c));
  }
  assert(lagStart("tbh", "tbh tuv") == 0);
  assert(lagStart("hello tbh tu", "tbh tuv") == 6);
  assert(lagStart("fixed", "tbh tuv") == Id::npos);
  assert(lagStart("git tbh", "tbh tuv") == Id::npos);
  assert(lagStart("t", "tbh tuv") == Id::npos);
  Stream s;
  for (auto c : std::u32string_view(U"hello  akuo  guko"))
    s.push(c, "us");
  assert(s.span + s.length == 10);
  s.clear();
  assert(s.previous.empty() && !s.span && !s.length);
  std::mt19937 rng(12);
  size_t randomHits = 0;
  for (int i = 0; i < 10000; i++) {
    s.clear();
    for (int j = 0; j < 11; j++) {
      const auto c = j == 5 ? U' ' : char32_t(U'a' + rng() % 26);
      if (!s.push(c, "us").empty()) {
        ++randomHits;
        break;
      }
    }
  }
  std::cout << "Native noise matches: " << randomHits << "/10000\n";
  assert(randomHits == 0);
  measure();
}
