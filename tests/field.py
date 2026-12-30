"""Read only this isolated GTK entry for the fixed test sentence.
The password control uses the identical harmless sample.
Never print the field contents.
"""
import os
from pathlib import Path
import gi
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk, GLib
window = Gtk.Window()
entry = Gtk.Entry()
if os.environ["CLIENT"] == "password":
    entry.set_input_purpose(Gtk.InputPurpose.PASSWORD)
    entry.set_visibility(False)
def preedit_changed(_, text):
    if text:
        Path("preedit-seen").touch()
entry.connect("preedit-changed", preedit_changed)
if os.environ["CLIENT"] == "changed":
    def replace(widget):
        widget.set_text("fixed")
        widget.set_position(-1)
        return False

    def change(widget):
        if widget.get_text() in ("יקךךם", "akuo"):
            # Finish GTK's insert before moving the caret to the new end.
            GLib.idle_add(replace, widget)
    entry.connect("changed", change)
window.add(entry)
window.connect("focus-in-event", lambda *_: Path("focused").touch())
window.show_all()
entry.grab_focus()
def verify():
    if entry.get_text() == os.environ["EXPECTED"] and not Path("preedit-seen").exists():
        Path("result").write_text("PASS")
    Gtk.main_quit()
GLib.timeout_add(7500 if os.environ["ARM"] == "expire" else 3200, verify)
Gtk.main()
