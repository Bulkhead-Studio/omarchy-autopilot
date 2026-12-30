// All edits are synchronous and confined to this plain text surface.
// INVARIANT: Only an uninterrupted tail typed here can be changed.
// Edits invalidate corrections. Focus loss stops remapping but keeps explicit undo.
import QtQuick
import "Pilot.js" as Pilot

TextEdit {
    id: field
    textFormat: TextEdit.PlainText
    wrapMode: TextEdit.Wrap
    inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
    property string mode: "auto"
    // Standalone editors infer the source. The widget supplies a verified seat.
    property string activeLayout: "auto"
    property var languages: ["us","il","ru"]
    property string from: ""
    property string to: ""
    property int runStart: 0
    property var stream: Pilot.stream()
    readonly property bool legacy: from === "il" && languages.includes("us")
    readonly property bool lookup: from !== "il" || languages.includes("ru")
    property bool converting: false
    property bool nativeTarget: false
    readonly property bool english: converting && to === "us"
    readonly property bool nativeEnglish: nativeTarget && to === "us"
    onLanguagesChanged: resetRun()
    onActiveLayoutChanged: layoutChanged(activeLayout)
    property bool canRevert: false
    property bool ready: false
    property bool awaitingWord: false
    property int start: 0
    property bool writing: false
    property int since: 12
    signal alert()
    signal layoutRequested(string target)

    function layoutChanged(target) {
        if (!canRevert) {
            if (from && target !== from) resetRun()
            return
        }
        if (target === to) nativeTarget = true
        else nativeTarget = converting = false
    }

    Timer {
        id: idle
        interval: 5000
        onTriggered: {
            // Keep only the range for explicit undo until the next edit.
            if (field.canRevert) field.converting = false
            else field.resetRun()
        }
    }
    Timer { id: quiet; interval: 1000 }

    function resetRun() {
        if (from) stream = Pilot.stream()
        if (idle) idle.stop()
        runStart = start = length
        from = to = ""
        nativeTarget = canRevert = converting = awaitingWord = ready = false
        since = 12
    }
    // TextEdit.clear() is itself undoable. Assigning text clears Qt's history.
    function discard() {
        // Qt ignores a same-value assignment after the last character is deleted.
        if (!length && (canUndo || canRedo)) text = " "
        text = ""
        resetAll()
    }
    function resetAll() {
        resetRun()
        quiet.stop()
    }
    onModeChanged: resetAll()
    onTextChanged: if (!writing) resetRun()
    onCursorPositionChanged: if (!writing) resetRun()
    onSelectedTextChanged: if (!writing) resetRun()
    onActiveFocusChanged: if (!activeFocus) {
        if (canRevert) converting = false
        else resetAll()
    }

    function eligible() {
        return activeFocus && !readOnly && !inputMethodComposing &&
               cursorPosition === length && selectionStart === selectionEnd
    }
    function replaceTail(inverse) {
        if (!eligible() || start >= length) return false
        const next = Pilot.translate(getText(start,length), inverse ? to : from, inverse ? from : to)
        writing = true
        remove(start,length)
        insert(start,next)
        cursorPosition = length
        writing = false
        ready = false
        nativeTarget = false
        canRevert = converting = !inverse
        layoutRequested(inverse ? from : to)
        idle.restart()
        return true
    }
    function correct() { return ready && replaceTail(false) }
    function revert() {
        if (!canRevert || !replaceTail(true)) return false
        resetRun()
        return true
    }

    // Hyprland notifications and Qt key events travel independently. For
    // shared punctuation, prefer physical XKB keycodes (or evdev minus 8).
    function isUS(c, scan) {
        if (!english) return false
        if (c === "'") {
            if (scan === 25 || scan === 17) return false // W
            if (scan === 48 || scan === 40) return true  // apostrophe
        }
        if (c === ",") {
            if (scan === 59 || scan === 51) return true  // comma
            if (scan === 48 || scan === 40) return false
        }
        if (c === "/") {
            if (scan === 24 || scan === 16) return false // Q
            if (scan === 61 || scan === 53) return true  // slash
        }
        return nativeEnglish && /^[ -~]$/.test(c)
    }
    function handle(c, scan) {
        if (!converting && canRevert) resetRun()
        if (!eligible() || c.length !== 1) { resetRun(); return false }
        const script = Pilot.source(c)
        if (converting) {
            // Keys queued during the desktop switch can still have the old layout.
            if (script === to && !nativeTarget) nativeTarget = true
            if (script && script !== from && script !== to) { resetRun(); return false }
            const native = to === "us" ? isUS(c,scan) : (script === to || (!script && nativeTarget))
            writing = true
            insert(length,native ? c : Pilot.translate(c,from,to))
            cursorPosition = length
            writing = false
            idle.restart()
            return true
        }
        if (length-runStart >= 48 || (script && from && script !== from)) resetRun()
        if (!from) {
            const id = activeLayout === "auto" ? (script || (c === "," ? "us" : "il")) : activeLayout
            if (languages.length < 2 || !languages.includes(id) || c === " " || (script && script !== id)) return false
            from = id
        }
        if (!Pilot.accepts(from,c)) { resetRun(); return false }
        writing = true
        insert(length,c)
        cursorPosition = length
        writing = false
        idle.restart()
        since++
        const target = lookup ? Pilot.push(stream,c,from) : ""
        const route = target && !(legacy && target === "us") && languages.includes(target)
        if (c === " " && !route) {
            if (legacy && stream.previous !== "ru") {
                const context = Pilot.context(getText(start,length),stream)
                awaitingWord = context.waiting
                if (context.start || awaitingWord) ready = false
                start += context.start
            }
            return true
        }
        let warn = false, likely = false
        ready = false
        if (route) {
            const offset = length - stream.span - stream.word.length
            if (Pilot.prose(getText(Math.max(0,offset-256),offset))) {
                start = offset
                to = target
                likely = true
            }
        }
        if (!likely && legacy && stream.previous === "ru") return true
        if (!likely && legacy && !awaitingWord) {
            const evidence = Pilot.candidate(stream,c)
            likely = evidence === 2
            warn = evidence > 0 && (mode !== "auto" || length-start >= 14)
            to = "us"
        }
        ready = mode !== "alert" && likely
        const converted = mode === "auto" && correct()
        if ((converted || (likely && mode !== "auto") || (warn && since >= 12)) && !quiet.running) {
            quiet.start()
            since = 0
            alert()
        }
        return true
    }

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Undo) && revert()) { event.accepted = true; return }
        if (event.key === Qt.Key_Return && (event.modifiers & Qt.ControlModifier)) {
            correct()
            event.accepted = true
            return
        }
        if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
        if (event.text.length && handle(event.text,event.nativeScanCode)) event.accepted = true
    }
}
