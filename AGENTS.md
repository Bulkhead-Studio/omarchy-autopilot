# אוטוPilot

Read [README](README.md) and [decisions](DECISIONS.md). [BarWidget.qml](BarWidget.qml) owns the shell interface and audio. [PilotEdit.qml](PilotEdit.qml) owns the edit boundary and [Pilot.js](Pilot.js) scores candidates. [scripts/layout](scripts/layout) applies and verifies explicit layout requests.

## Verification

```sh
scripts/check-docs.sh
scripts/check-private.sh
scripts/check-invariants.py --self-test
omarchy plugin validate .
scripts/test
python3 scripts/evaluate.py
python3 scripts/measure.py
python3 scripts/measure-ime.py
omarchy agent look plugin .
```

The optional evaluation needs Hebrew and Russian WebKitGTK translation catalogs. Additional Latin-language catalogs expand the negative cases. Both benchmarks accept `--before /path/to/old/source`. Report offscreen Qt process peak RSS and CPU separately from Fcitx handler timings and the running shell. Test audible output interactively.

Use synthetic input for tests. Check all six directions across US, Israeli and Russian layouts. Run `python3 scripts/languages.py --check` to verify physical key mappings against XKB. Regenerate the word profiles with `python3 scripts/languages.py` only on a deliberate vocabulary refresh with Hebrew and Russian gettext catalogs. For a deliberate refresh of the bundled weights and tone run `python3 scripts/build.py` on a system with Hebrew gettext catalogs, then rerun verification.

Use `tests/ime` for the optional [Fcitx module](ime/pilot.cpp). It runs synthetic drafts on isolated Sway displays with Foot, tmux, Codex CLI and GTK. It needs a private D-Bus socket and a writable temporary directory. Do not run these inputs against the live desktop.

Work directly on `main` with linear commits (no feature branches, worktrees, or PRs); run the fast gate before pushing.
