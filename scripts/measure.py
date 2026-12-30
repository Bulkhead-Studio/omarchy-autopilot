"""Median process CPU and peak RSS in fresh, alternating offscreen Qt runs.
Only synthetic drafts. Includes startup, editor, resets and assertion costs.
An optional prior source directory lets the same runner compare both versions.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RUNNER = "/usr/lib/qt6/bin/qmltestrunner"
loops = 200
ordinary = "this is a typical message about the weather today "
workloads = {
    "insert": ("baseline", ordinary, ordinary),
    "ordinary": ("auto", ordinary, ordinary),
    "correct": ("auto", "יקךךם ים' שרק טםו גםןמע אםגשט ", "hello how are you doing today "),
    "alert": ("alert", "יקךךם ים' שרק טםו גםןמע אםגשט ", "יקךךם ים' שרק טםו גםןמע אםגשט "),
    "reverse": ("auto", "akuo nv akunl", "שלום מה שלומך"),
    "russian": ("auto", "ghbdtn vbh", "привет мир"),
}


def measure(folder, name):
    mode, phrase, expected = workloads[name]
    call = "edit.insert(edit.length,c)" if name == "insert" else "if (!edit.handle(c)) edit.insert(edit.length,c)"
    (folder/"tests/tst_Bench.qml").write_text(f"""
import QtQuick
import QtTest
import ".."
TestCase {{
    name: "Bench"
    visible: true
    when: windowShown
    PilotEdit {{ id: edit; width: 550; mode: "{mode}" }}
    function test_run() {{
        edit.forceActiveFocus()
        for (let i = 0; i < {loops}; i++) {{
            edit.discard()
            for (let c of {json.dumps(phrase)}) {{ {call} }}
            compare(edit.text, {json.dumps(expected)})
        }}
    }}
}}
""")
    proc = subprocess.Popen([RUNNER, "-input", "tests"], cwd=folder,
                            env=dict(os.environ, QT_QPA_PLATFORM="offscreen"),
                            stdout=subprocess.PIPE)
    output = proc.stdout.read()
    _, status, stats = os.wait4(proc.pid, 0)
    proc.returncode = os.waitstatus_to_exitcode(status)
    if proc.returncode or b"0 skipped" not in output:
        raise SystemExit(output.decode())
    return (stats.ru_utime + stats.ru_stime)*1e6/(loops*len(phrase)), stats.ru_maxrss/1024


args = argparse.ArgumentParser()
args.add_argument("--before",type=Path)
before = args.parse_args().before
with tempfile.TemporaryDirectory() as tmp:
    runs = {}
    for version, source in (("before",before),("current",ROOT)):
        if not source:
            continue
        folder = Path(tmp)/version
        (folder/"tests").mkdir(parents=True)
        for file in [source/"PilotEdit.qml", *source.glob("*.js")]:
            shutil.copy(file, folder)
        for name in workloads:
            if name in ("reverse","russian") and not (folder/"Languages.js").exists():
                continue
            runs[folder,name] = []
    for i in range(5):
        for folder,name in (list(runs) if i % 2 == 0 else reversed(runs)):
            runs[folder,name].append(measure(folder,name))
    for (folder,name), samples in runs.items():
        cpu, rss = map(median, zip(*samples))
        print(f"{folder.name:8s} {name:9s} {cpu:.1f} CPU us/character, {rss:.1f} MiB peak RSS")
