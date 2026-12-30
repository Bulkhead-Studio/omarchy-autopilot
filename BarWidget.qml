// The bar owns preferences, sound and serialized layout changes.
// The writing surface exists only while the panel is open.
// INVARIANT: No draft text is sent to IPC, settings or a process.
import QtQuick
import Quickshell
import "Scope.js" as Scope
import Quickshell.Io
import Quickshell.Hyprland
import qs.Ui
import qs.Commons
import qs.Commons as Commons

Panel {
    id: root
    moduleName: "studio.bulkhead.autopilot"
    ipcTarget: moduleName
    implicitWidth: icon.implicitWidth
    implicitHeight: icon.implicitHeight
    readonly property string homeDir: Quickshell.env("HOME")
    readonly property string configDir: Quickshell.env("XDG_CONFIG_HOME") || homeDir + "/.config"
    property var policy: Scope.load(preferences.text())
    property bool saveFailed: false
    readonly property bool audible: policy.sound
    readonly property bool available: ime.result === 0 && !ime.running
    property var runningApps: []
    function save(scope, apps, sound, languages) {
        const next = {scope: scope, apps: apps, sound: sound, languages: languages || policy.languages}
        saveFailed = false
        preferences.setText(JSON.stringify(next) + "\n")
    }
    FileView {
        id: preferences
        path: root.configDir + "/omarchy/autopilot.json"
        printErrors: false
        atomicWrites: true
        blockLoading: true
        watchChanges: true
        onFileChanged: reload()
        onSaveFailed: { root.saveFailed = true; reload() }
    }
    // Check on open. Only an explicit click may build code and restart Fcitx.
    // Keep the process outside the draft so closing the panel is harmless.
    Process {
        id: ime
        property int result: -1
        property bool installing: false
        readonly property string helper: decodeURIComponent(Qt.resolvedUrl("scripts/ime").toString().replace(/^file:\/\//, ""))
        function run(install) {
            if (running) return
            installing = install
            command = ["timeout", install ? "120" : "3", helper, install ? "install" : "status"]
            running = true
        }
        onExited: code => {
            result = code
            if (code === 0 && root.opened && root.policy.scope === "apps") listApps.running = true
        }
    }
    Process {
        id: listApps
        command: ["timeout","1",decodeURIComponent(Qt.resolvedUrl("scripts/apps").toString().replace(/^file:\/\//, ""))]
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.runningApps = Scope.ids(JSON.parse(text)) }
                catch (e) { root.runningApps = [] }
            }
        }
    }
    onOpenedChanged: {
        if (opened) ime.run(false)
        if (!opened) runningApps = []
    }
    // One coalesced, asynchronous seat query per layout/config change.
    // Fcitx reads this metadata only on a likely correction. No text is shared.
    property string activeLayout: ""
    property string availableIds: ""
    readonly property var supported: availableIds ? availableIds.split(",") : []
    readonly property string enabledIds: supported.filter(id => policy.languages.includes(id)).join(",")
    readonly property var enabledLayouts: enabledIds ? enabledIds.split(",") : []
    FileView {
        id: snapshot
        path: Quickshell.env("XDG_RUNTIME_DIR") + "/autopilot-" + Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE") + ".json"
        atomicWrites: true
        printErrors: false
    }
    function updateSeat(data) {
        const ids = Scope.languages(data.available || [])
        availableIds = ids.join(",")
        activeLayout = ids.includes(data.active) ? data.active : ""
        if (moduleName !== "preview" && Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE"))
            snapshot.setText(JSON.stringify({active:activeLayout,available:ids}) + "\n")
    }
    Process {
        id: discover
        property bool pending: false
        command: ["timeout","1",keyboard.helper,"status"]
        function refresh() {
            if (running) pending = true
            else running = true
        }
        stdout: StdioCollector {
            waitForEnd: true
            onStreamFinished: {
                if (discover.pending) return
                try { root.updateSeat(JSON.parse(text)) }
                catch (e) { root.updateSeat({}) }
            }
        }
        onExited: {
            if (pending) { pending = false; Qt.callLater(refresh) }
        }
    }
    Timer { id: refreshSeat; interval: 25; onTriggered: discover.refresh() }
    Component.onCompleted: discover.refresh()
    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "activelayout" || event.name === "configreloaded")
                refreshSeat.restart()
        }
    }
    property bool audioError: false
    property string mode: "auto"
    Translations { id: strings; directory: Qt.resolvedUrl("i18n") }
    BarIconButton {
        id: icon
        anchors.fill: parent
        bar: root.bar
        text: "󰌌"
        tooltipText: "\u200eאוטוPilot"
        onPressed: root.toggle()
    }
    Process {
        id: tone
        command: ["timeout", "1", "pw-play", decodeURIComponent(Qt.resolvedUrl("assets/chirp.wav").toString().replace(/^file:\/\//, ""))]
        onExited: code => root.audioError = code !== 0
    }
    // Live outside the draft so closing the panel cannot abort a committed switch.
    Process {
        id: keyboard
        property string desired: ""
        property string desiredSource: ""
        property string applying: ""
        property bool failed: false
        readonly property string helper: decodeURIComponent(Qt.resolvedUrl("scripts/layout").toString().replace(/^file:\/\//, ""))
        function request(target, source) {
            if (!root.enabledLayouts.includes(target)) return
            desiredSource = source
            desired = target
            failed = false
            if (running) return
            applying = target
            command = ["timeout", "1", helper, target, source]
            running = true
        }
        onExited: code => {
            if (desired !== applying) {
                request(desired, desiredSource)
                return
            }
            failed = code !== 0
            if (panel.focusTarget) panel.focusTarget.layoutChanged(failed ? "" : applying)
        }
    }
    KeyboardPanel {
        id: panel
        anchorItem: icon
        owner: root
        bar: root.bar
        open: root.opened
        focusTarget: loadedContent && loadedContent.item ? loadedContent.item.editor : null
        contentWidth: panel.fittedContentWidth(Style.space(510))
        contentHeight: panel.fittedContentHeight(panel.loadedContentHeight)
        content: Loader {
            width: parent.width
            active: root.opened
            sourceComponent: Column {
                id: body
                property alias editor: edit
                property int count: 0
                spacing: Style.space(12)
                Keys.onEscapePressed: root.close()
                component Caption: Text {
                    textFormat: Text.PlainText
                    color: Commons.Color.popups.text
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                }
                Item {
                    width: parent.width
                    height: Math.max(titleRow.implicitHeight, sound.implicitHeight)
                    Row {
                        id: titleRow
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.space(8)
                        Caption {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "󰌌"
                            font.pixelSize: Style.font.title
                            color: root.available && root.policy.scope !== "panel" ? Commons.Color.accent : Commons.Color.popups.text
                        }
                        Caption {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "\u200eאוטוPilot"
                            font.bold: true
                            font.pixelSize: Style.font.subtitle
                        }
                    }
                    Button {
                        id: sound
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: strings.t(root.audible ? "sound" : "muted")
                        selected: root.audible
                        onClicked: { root.save(root.policy.scope,root.policy.apps,!root.audible); edit.forceActiveFocus() }
                    }
                }
                ButtonGroup {
                    id: scopes
                    options: ["panel","apps","system"].map(m => ({value:m, label:strings.t(m)}))
                    value: root.policy.scope
                    visible: root.available
                    onChanged: value => {
                        root.save(value,root.policy.apps,root.audible)
                        if (value === "apps") listApps.running = true
                        edit.forceActiveFocus()
                    }
                }
                Caption {
                    width: parent.width
                    wrapMode: Text.Wrap
                    opacity: 0.85
                    text: {
                        if (root.saveFailed) return strings.t("saveError")
                        if (ime.running) return strings.t(ime.installing ? "installing" : "checking")
                        if (root.available) return strings.t(root.policy.scope === "panel" ? "local" : "terminal")
                        switch (ime.result) {
                        case 10: return strings.t("missing")
                        case 11: return strings.t("outdated")
                        case 12: return strings.t("inactive")
                        case 13: return strings.t("dependencies")
                        case 14: return strings.t("busy")
                        default: return strings.t("installError")
                        }
                    }
                }
                Caption {
                    width: parent.width
                    wrapMode: Text.Wrap
                    visible: !root.available && !ime.running
                    text: strings.t("restart").arg(strings.t(root.policy.scope))
                }
                Row {
                    visible: !root.available && !ime.running
                    spacing: Style.space(6)
                    Button {
                        focusable: true
                        bordered: true
                        text: strings.t(ime.result === 10 ? "install" : "repair")
                        onClicked: ime.run(true)
                    }
                    Button {
                        visible: root.policy.scope !== "panel"
                        focusable: true
                        text: strings.t("panel")
                        onClicked: root.save("panel", root.policy.apps, root.audible)
                    }
                }
                Flickable {
                    id: appList
                    visible: root.available && root.policy.scope === "apps"
                    width: parent.width
                    height: Math.min(Style.space(142),contentHeight)
                    contentHeight: appColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    Column {
                        id: appColumn
                        width: parent.width
                        Repeater {
                            model: Scope.ids(root.runningApps.concat(root.policy.apps)).sort()
                            Button {
                                required property string modelData
                                width: appColumn.width
                                leftAlign: true
                                selected: root.policy.apps.includes(modelData)
                                text: (selected ? "✓  " : "+  ") + modelData
                                onClicked: root.save("apps",Scope.toggle(root.policy.apps,modelData),root.audible)
                            }
                        }
                    }
                }
                Rectangle { width: parent.width; height: 1; color: Commons.Color.foreground; opacity: 0.22 }
                Row {
                    spacing: Style.space(8)
                    Caption { anchors.verticalCenter: parent.verticalCenter; text: strings.t("languages") }
                    Repeater {
                        model: root.supported
                        Button {
                            required property string modelData
                            bordered: true
                            selected: root.policy.languages.includes(modelData)
                            text: strings.t(modelData)
                            onClicked: {
                                root.save(root.policy.scope,root.policy.apps,root.audible,
                                          Scope.toggle(root.policy.languages,modelData))
                                edit.forceActiveFocus()
                            }
                        }
                    }
                }
                Caption { text: strings.t("draft"); font.bold: true }
                Item {
                    width: parent.width
                    height: modes.implicitHeight
                    ButtonGroup {
                        id: modes
                        options: ["auto","assist","alert"].map(m => ({value:m, label:strings.t(m)}))
                        value: root.mode
                        onChanged: value => { root.mode = value; edit.forceActiveFocus() }
                    }
                    Caption {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: strings.t("alerts").arg(Commons.I18n.formatNumber(body.count))
                        opacity: 0.75
                    }
                }
                Rectangle {
                    width: parent.width
                    height: Style.space(156)
                    radius: Style.space(8)
                    color: Commons.Color.background
                    border.color: edit.activeFocus ? Commons.Color.accent : Commons.Color.foreground
                    Flickable {
                        id: viewport
                        anchors.fill: parent
                        anchors.margins: Style.space(12)
                        clip: true
                        contentWidth: width
                        contentHeight: edit.height
                        boundsBehavior: Flickable.StopAtBounds
                        Caption {
                            visible: !edit.length
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: strings.t("sample")
                            opacity: 0.6
                        }
                        PilotEdit {
                            id: edit
                            width: viewport.width
                            height: Math.max(contentHeight,viewport.height)
                            mode: root.mode
                            languages: root.enabledLayouts
                            activeLayout: root.activeLayout
                            Accessible.name: strings.t("editor")
                            color: Commons.Color.foreground
                            selectionColor: Commons.Color.accent
                            selectedTextColor: Commons.Color.background
                            font.family: Style.font.family
                            font.pixelSize: Style.font.subtitle
                            selectByMouse: true
                            onCursorRectangleChanged: {
                                const r = cursorRectangle
                                if (r.y < viewport.contentY) viewport.contentY = r.y
                                else if (r.y+r.height > viewport.contentY+viewport.height)
                                    viewport.contentY = r.y+r.height-viewport.height
                            }
                            onLayoutRequested: target => keyboard.request(target, edit.canRevert ? edit.from : edit.to)
                            onAlert: {
                                body.count++
                                if (root.audible && !tone.running) tone.running = true
                            }
                        }
                    }
                }
                Item {
                    width: parent.width
                    height: clear.implicitHeight
                    Caption {
                        anchors.verticalCenter: parent.verticalCenter
                        color: Commons.Color.accent
                        text: strings.t(keyboard.failed ? "layoutError" : root.audioError ? "mutedError"
                                      : root.enabledLayouts.length < 2 ? "needLayouts"
                                      : !root.enabledLayouts.includes(root.activeLayout) ? "paused"
                                      : edit.converting ? "switched"
                                      : edit.ready ? "possible" : "waiting")
                    }
                    Row {
                        anchors.right: parent.right
                        spacing: Style.space(6)
                        Button {
                            visible: edit.canRevert || edit.ready
                            text: strings.t(edit.canRevert ? "undo" : "fix")
                            selected: true
                            onClicked: { edit.forceActiveFocus(); if (edit.canRevert) edit.revert(); else edit.correct() }
                        }
                        Button {
                            id: clear
                            text: strings.t("clear")
                            onClicked: { edit.discard(); body.count = 0; edit.forceActiveFocus() }
                        }
                    }
                }
                Caption { text: strings.t("here"); opacity: 0.7 }
            }
        }
    }
}
