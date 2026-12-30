<p align="center">
  <img src="assets/omarchy-autopilot-banner.svg" width="820" alt="אוטוPilot — Offline English, Hebrew and Russian keyboard correction for Omarchy" />
</p>

<p align="center">
  <a href="https://omarchy.org/"><img src="https://img.shields.io/badge/Omarchy-4.6.1-5cc9b0?style=flat-square&labelColor=101116" alt="Omarchy 4.6.1" /></a>
  <a href="scripts/check-invariants.py"><img src="https://img.shields.io/badge/Checks-Self--Tested-3f9972?style=flat-square&labelColor=101116" alt="Self-tested invariants" /></a>
  <a href="SECURITY.md"><img src="https://img.shields.io/badge/Privacy-Local_Only-3f9972?style=flat-square&labelColor=101116" alt="Local-only privacy boundary" /></a>
  <a href="DECISIONS.md"><img src="https://img.shields.io/badge/Decisions-DECISIONS.md-efe9df?style=flat-square&labelColor=101116" alt="Design decisions" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-efe9df?style=flat-square&labelColor=101116" alt="MIT License" /></a>
</p>

---

**אוטוPilot** fixes phrases typed with the wrong keyboard layout. It works offline in all six directions between US English, Hebrew and Russian. A correction switches compatible Hyprland keyboards to the intended layout and can play a short chirp.

| Typed | Corrected | Switch |
| --- | --- | --- |
| `akuo guko` | שלום עולם | English to Hebrew |
| `יקךךם 'םרךג` | hello world | Hebrew to English |
| `ghbdtn vbh` | привет мир | English to Russian |

<img src="assets/panel.png" width="475" alt="System-wide scope and the temporary writing panel">

## Start here

Click the keyboard icon or run `omarchy-shell studio.bulkhead.autopilot toggle`. The panel works by itself. For other apps, click **Install Fcitx module**, then choose **Selected apps** or **System-wide**. Scope, layouts and sound preferences persist.

Under **Layouts**, choose at least two installed standard layouts. Autopilot enables every supported layout by default, including on upgrade. With three selected, it looks for evidence that consecutive words belong to the same destination. If the evidence is ambiguous, it waits. Extra layouts can stay installed in any order. Correction pauses while an unsupported or deselected layout is active.

| Scope | Where correction runs |
| --- | --- |
| Panel only | Only the panel draft. This is the default. |
| Selected apps | Choose from open app IDs. Click a checked ID to remove it. A browser rule covers the whole browser. |
| System-wide | Supported Fcitx fields, excluding fields marked sensitive, password, URL, email, numeric or input-method disabled. |

**Text fields.** Typing appears immediately without an input-method underline. A likely mistake is replaced only if the field reports the exact expected text at the cursor and there is no selection. When an editor reports keystrokes in batches, Autopilot waits for the full phrase at the original position. A changed range cancels correction. The detector keeps up to five seconds of continuity between keystrokes. For ambiguous openings such as `גם` (“also” or the keys for “do”), it checks the next word before including the opening. Without surrounding-text support, only Hebrew to English detection can signal and switch layouts. It leaves the text alone.

**Codex CLI.** Terminal features only handle English typed on the Hebrew layout. In Omarchy’s dedicated Foot agent window, automatic detection signals and switches to English for subsequent keystrokes. It leaves the terminal draft intact. The [foreground check](scripts/codex-switch) requires the packaged Codex binary running directly under Foot. It excludes tmux, wrappers and ordinary shells.

**One-phrase correction.** In a supported terminal, press **Ctrl+Alt+I** before typing. Start within five seconds. This explicit mode uses temporary composition, which the terminal may underline. Escape cancels, Return commits without submitting and a pause commits the original. Never arm it for a secret or shell command.

<img src="assets/apps.png" width="365" alt="Selected apps with an example terminal checked">

**Panel draft** has separate Auto, Assist and Alert modes. Ctrl+Enter accepts a suggestion and Ctrl+Z restores the original keystrokes and source layout for the current correction. Other apps use their own undo behavior. Copy anything you wish to keep before closing. Closing clears this draft.

## Install

```sh
omarchy plugin add https://github.com/Bulkhead-Studio/omarchy-autopilot.git
omarchy plugin enable studio.bulkhead.autopilot --after omarchy.keyboard-layout
```

The panel draft works immediately. If `omarchy plugin list` shows an earlier Autopilot build under another ID, follow [Remove](#remove) with that ID first, but keep the preferences file. This version reads the same settings.

For app scopes, review [the module](ime/pilot.cpp) and [privacy notes](SECURITY.md). Finish typing before clicking **Install Fcitx module**. The button builds locally, restarts your input service and checks that Fcitx loaded the module. Fresh installs start in **Panel only**. Reinstalling restores your saved scope.

For terminal setup or to see build errors, run the same installer directly.

```sh
cd ~/.config/omarchy/plugins/studio.bulkhead.autopilot
scripts/ime install
scripts/ime status
```

If Fcitx fails to load the module, check `journalctl --user -u omarchy-fcitx5.service -b`.

### Dependencies

Autopilot downloads nothing and needs no root access. Install anything missing with your package manager.

| Needed for | Dependency |
| --- | --- |
| Panel and layout switching | Omarchy shell on Hyprland (`hyprctl`), Bash, `jq` and GNU `timeout` from coreutils |
| Chirp sound (optional) | `pw-play` from PipeWire. Without it, correction still works and the panel reports that audio is unavailable. |
| App scopes (optional) | Omarchy's Fcitx 5 service (`omarchy-fcitx5.service`) with the Fcitx 5 development files, `g++`, `pkg-config`, Python 3, `json-c` and `flock` from util-linux |

## Update

```sh
omarchy plugin update studio.bulkhead.autopilot
```

Then open the panel. It checks the module without restarting anything. If you use app scopes, click **Repair Fcitx module** if prompted, or run `scripts/ime install` from the plugin folder. Repair rebuilds the module for the new version, restarts Fcitx and keeps your saved scope. It also handles a missing library or an older installation.

If the widget still shows the previous version or the layout buttons are missing, run `omarchy restart shell` to reload the widget and refresh keyboard information.

## Remove

If you installed the Fcitx module, remove it first, while the plugin folder still exists. This deletes the module and its addon entry, then restarts Fcitx.

```sh
~/.config/omarchy/plugins/studio.bulkhead.autopilot/scripts/ime remove
```

Then remove the plugin.

```sh
omarchy plugin remove studio.bulkhead.autopilot
```

If you removed the plugin before unloading the optional module, remove the leftover files and restart Fcitx manually:

```sh
rm -f ~/.local/share/fcitx5/addon/autopilot.conf ~/.local/lib/omarchy-autopilot/libautopilot.so ~/.local/lib/omarchy-autopilot/install.lock
rmdir ~/.local/lib/omarchy-autopilot 2>/dev/null || true
systemctl --user restart omarchy-fcitx5.service
```

Your preferences are kept for a later reinstall. To delete them too, run `rm ~/.config/omarchy/autopilot.json`.

## Limits

Tested under Omarchy 4.6.1 (ARM64) and 4.6.3 (x86_64). Clients must send supported input-method events. App IDs can differ from window classes. An app that omits or mislabels field metadata can defeat field exclusions. Embedded terminals may look like ordinary text fields. Choose Selected apps to limit exposure.

Short words, names and punctuation can be ambiguous. Unfamiliar words may be missed or only part of a phrase may change. Autopilot targets unshifted keys on standard `us`, `il` and `ru` layouts. It skips duplicate layout IDs and variants such as Dvorak. Hyprland keyboards must agree on the layout list, variants and current index. Keep the widget enabled for app corrections.

See [verification](AGENTS.md), [tradeoffs](DECISIONS.md), [layout profiles](scripts/languages.py) and [Hebrew to English scoring](scripts/build.py).

## License

[Bulkhead Studio](https://github.com/Bulkhead-Studio) maintains Autopilot and releases it under the [MIT License](LICENSE).
