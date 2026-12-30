"""Replay held-out WebKit strings and seeded noise. No desktop input or network.

Scores are for normalized UI strings, not conversational accuracy. Count a
partial edit separately. Guard ordinary text, including other Latin languages
typed on the US layout. Exercise the actual editor and its incremental path.
"""
from gettext import GNUTranslations
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
samples = {}
for lang in ("us", "il", "ru", "de", "fr", "es", "it", "pt_BR", "nl"):
    locale = {"us": "he", "il": "he"}.get(lang, lang)
    folder = Path("/usr/share/locale", locale, "LC_MESSAGES")
    source = next(iter(sorted(folder.glob("WebKitGTK-*.mo"), reverse=True)), None)
    if not source:
        if lang in ("us", "il", "ru"):
            raise SystemExit(f"Need a WebKitGTK catalog in {folder}")
        print("Skipped missing WebKitGTK catalog for", lang)
        continue
    with source.open("rb") as f:
        catalog = GNUTranslations(f)._catalog
    pattern = {"il": "[א-ת]+", "ru": "[а-яё]+"}.get(lang, "[a-z]+")
    phrases = set()
    for pair in catalog.items():
        text = pair[lang != "us"]
        if isinstance(text, str):
            line = " ".join(re.findall(pattern, text.lower()))
            if " " in line and 10 <= len(line) <= 96:
                phrases.add(line)
    samples[lang] = sorted(phrases)
    assert phrases

with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    (folder/"tests").mkdir()
    for name in ("PilotEdit.qml", "Model.js", "Pilot.js", "Openings.js", "Languages.js"):
        shutil.copy(root/name, folder)
    (folder/"tests/tst_Catalog.qml").write_text("""
import QtQuick
import QtTest
import ".."
import "../Pilot.js" as Pilot
TestCase {
    name: "Catalog"
    visible: true
    when: windowShown
    PilotEdit { id: edit; width: 550 }
    function test_catalog() {
        edit.forceActiveFocus()
        const samples = """ + json.dumps(samples) + """
        let falseEdits=0
        for (const language of Object.keys(samples)) {
            const supported = ["us","il","ru"].includes(language)
            for (const source of (supported ? ["us","il","ru"] : ["us"])) {
                let converted=0, exact=0
                const normal = !supported || language === source
                edit.activeLayout = source
                for (const sample of samples[language]) {
                    edit.discard()
                    const raw = normal ? sample : Pilot.translate(sample,language,source)
                    for (const c of raw)
                        if (!edit.handle(c)) edit.insert(edit.length,c)
                    if (edit.text !== raw) converted++
                    if (edit.text === sample) exact++
                }
                if (normal) falseEdits += converted
                else verify(exact >= 0.60 * samples[language].length, language+" on "+source)
                console.log(language, "on", source, samples[language].length,
                            "changed",converted,"exact",exact)
            }
        }
        compare(falseEdits,0)
    }
    function test_noise() {
        let seed=42, hits=0
        for (let i=0; i<10000; i++) {
            const state=Pilot.stream()
            for (let j=0; j<11; j++) {
                seed=(1664525*seed+1013904223)>>>0
                const c=j===5 ? " " : String.fromCharCode(97+Math.floor(26*seed/4294967296))
                if (Pilot.push(state,c,"us")) { hits++; break }
            }
        }
        console.log("Random lowercase pairs flagged",hits,"of 10000")
        compare(hits,0)
    }
}
""")
    subprocess.run(["/usr/lib/qt6/bin/qmltestrunner","-input","tests"],cwd=folder,
                   env=dict(os.environ,QT_QPA_PLATFORM="offscreen"),check=True)
