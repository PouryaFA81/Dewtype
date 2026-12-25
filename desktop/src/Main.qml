import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Window {
    id: panel
    property bool pinned: !compactEdge
    property bool previewing: false
    property bool suppressHover: false
    property bool moving: false
    readonly property bool expanded: !compactEdge || pinned || previewing || moving || edgeInput.dragging
    readonly property int railWidth: 17
    readonly property int railHeight: 66
    width: compactEdge ? 56 : 328
    height: compactEdge ? 229 : globalShortcut.available || compositorShortcuts ? 370 : 330
    onExpandedChanged: edgeInput.showPanel(expanded)
    visible: false
    title: qsTr("Dewtype")
    color: "transparent"
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent

    Workspace { id: workspace; objectName: "transcriptWorkspace" }

    function openWorkspace() { workspace.openWorkspace() }

    readonly property bool listening: backend.state === "listening"
    readonly property bool processing: backend.state === "processing"
    readonly property bool busy: listening || processing
    readonly property color ink: theme.light ? "#252021" : "#f7f0e9"
    readonly property color subdued: theme.light ? "#615658" : "#bcb0b4"
    readonly property color line: theme.light ? "#d1bfc2" : "#4b3b43"

    Timer {
        id: hidePreview
        interval: 220
        onTriggered: if (!edgeInput.hovered && !panel.moving && !edgeInput.dragging) panel.previewing = false
    }

    Connections {
        target: edgeInput
        function onDraggingChanged() {
            if (edgeInput.dragging) hidePreview.stop()
            else if (!edgeInput.hovered && !panel.moving) hidePreview.restart()
        }
        function onHoveredChanged() {
            if (edgeInput.hovered) {
                hidePreview.stop()
                if (!panel.suppressHover) panel.previewing = true
            } else {
                panel.suppressHover = false
                hidePreview.restart()
            }
        }
    }

    EdgeMenu {
        anchors.fill: parent
        visible: compactEdge
        expanded: panel.expanded
        pinned: panel.pinned
        listening: panel.listening
        processing: panel.processing
        onTogglePin: panel.pinned ? panel.minimizePanel() : panel.pinned = true
        onMovingChanged: function(active) {
            panel.moving = active
            if (active) hidePreview.stop()
            else if (!edgeInput.hovered) hidePreview.restart()
        }
        onSettings: { workspace.openWorkspace(); workspace.openDictationSettings() }
    }

    function minimizePanel() {
        hidePreview.stop()
        // A click on the edge tab must stay collapsed until the pointer
        // really leaves, even if the tab remains under the stationary cursor.
        suppressHover = edgeInput.hovered
        previewing = false
        pinned = false
    }

    Item {
        visible: !compactEdge
        width: 328
        height: parent.height
        x: compactEdge && edgeInput.leftEdge ? panel.railWidth : 0

    Rectangle {
        anchors.fill: parent
        radius: 24
        color: theme.light ? "#f6eee6" : solidMode ? "#000000" : "#171014"
        opacity: solidMode ? 1 : 0.95
        border.width: 1
        border.color: panel.line
    }

    ColumnLayout {
        anchors { fill: parent; margins: 18 }
        spacing: 9

        RowLayout {
            spacing: 9
            Image {
                source: "qrc:/dewtype.svg"
                Layout.preferredWidth: 29; Layout.preferredHeight: 29
                Accessible.ignored: true
            }
            ColumnLayout {
                spacing: 0
                Label { text: qsTr("Dewtype"); color: panel.ink; font.pixelSize: 21; font.weight: Font.DemiBold }
                Label { text: ownServer.enabled ? qsTr("Own server enabled")
                      : backend.autoDetect ? qsTr("Offline · English / Persian") : qsTr("Offline dictation"); color: panel.subdued; font.pixelSize: 12 }
            }
            Item { Layout.fillWidth: true }
            ToolButton {
                text: qsTr("Files")
                Accessible.name: qsTr("Open transcription workspace")
                onClicked: panel.openWorkspace()
            }
            ToolButton {
                text: compactEdge ? "−" : "×"
                Accessible.name: compactEdge ? qsTr("Minimize Dewtype") : qsTr("Close Dewtype")
                onClicked: {
                    if (compactEdge) panel.minimizePanel()
                    else { backend.cancel(); panel.close() }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            color: theme.light ? "#edddd9" : "#23191f"
            border.color: panel.line
            border.width: 1
            radius: 16
            Row {
                anchors.centerIn: parent
                spacing: 5
                Repeater {
                    model: 21
                    delegate: Item {
                        required property int index
                        width: 4; height: 32
                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width
                            radius: width / 2
                            height: !panel.busy ? 4 :
                                (panel.listening && !stillMode
                                    ? 4 + 25 * backend.level * Math.max(0.10, Math.sin((index + 1) * 0.64) ** 2)
                                    : 4 + (11 - Math.abs(index - 10)) * 1.4)
                            color: panel.busy ? theme.accent : panel.subdued
                            opacity: panel.busy ? 1 : 0.55
                            Behavior on height { enabled: !stillMode; NumberAnimation { duration: 115 } }
                            SequentialAnimation on opacity {
                                running: panel.processing && !stillMode
                                loops: Animation.Infinite
                                NumberAnimation { from: 0.48; to: 1; duration: 480 + index * 12 }
                                NumberAnimation { from: 1; to: 0.48; duration: 480 + index * 12 }
                            }
                        }
                    }
                }
            }
        }
        Label {
            text: packs.running ? qsTr("Downloading verified model… %1%").arg(Math.floor(packs.progress * 100))
                  : packs.problem.length ? packs.problem
                  : !packs.installed ? qsTr("Download the language pack to dictate offline.") : backend.message
            color: panel.subdued
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Accessible.name: backend.message
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            ActionButton {
                Layout.fillWidth: true
                text: panel.listening ? qsTr("Listening") : qsTr("Hold to talk")
                highlighted: true
                enabled: packs.installed && !packs.running && !panel.processing
                onPressed: backend.begin()
                onReleased: backend.finish()
                onCanceled: backend.cancel()
            }
            Button {
                text: packs.running ? qsTr("Cancel") : !packs.installed ? qsTr("Download")
                    : panel.listening ? qsTr("Finish") : panel.processing ? qsTr("Cancel") : qsTr("Start")
                onClicked: {
                    if (packs.running) packs.cancel()
                    else if (!packs.installed) packs.download()
                    else if (panel.listening) backend.finish()
                    else if (panel.processing) backend.cancel()
                    else backend.begin()
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            ComboBox {
                Layout.fillWidth: true
                objectName: "panelLanguage"
                model: [{code: "auto", label: qsTr("Auto-detect")}].concat(Array.from(languageOptions))
                textRole: "label"
                valueRole: "code"
                currentIndex: backend.autoDetect ? 0 : backend.languageIndex + 1
                enabled: !panel.busy && !packs.running
                Accessible.name: qsTr("Recognition language")
                onActivated: {
                    backend.autoDetect = currentValue === "auto"
                    if (!backend.autoDetect) backend.language = currentValue
                }
            }
            Button {
                text: qsTr("Copy text")
                enabled: !panel.busy && backend.transcript.length > 0
                onClicked: backend.copy()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: globalShortcut.available || compositorShortcuts
            Label {
                Layout.fillWidth: true
                text: compositorShortcuts ? qsTr("Hold Right Super to talk · Right Super + Space to start / stop")
                      : globalShortcut.status.length ? globalShortcut.status : qsTr("Set a system-wide hold shortcut.")
                color: panel.subdued
                wrapMode: Text.Wrap
                font.pixelSize: 11
            }
            Button {
                visible: !compositorShortcuts
                text: globalShortcut.pending ? qsTr("Cancel") : globalShortcut.registered ? qsTr("Turn off") : qsTr("Shortcut")
                enabled: !panel.busy
                onClicked: globalShortcut.toggle()
            }
        }
        Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            text: backend.transcript.length > 0 ? backend.transcript : qsTr("Your transcript appears here.")
            color: backend.transcript.length > 0 ? panel.ink : panel.subdued
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            font.pixelSize: 13
            verticalAlignment: Text.AlignVCenter
        }
    }
    }
}
