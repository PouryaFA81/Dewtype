import QtQuick
import QtQuick.Controls

Item {
    id: island
    required property bool expanded
    required property bool pinned
    required property bool listening
    required property bool processing
    signal togglePin
    signal settings
    signal movingChanged(bool active)

    readonly property bool busy: listening || processing
    readonly property color shell: theme.light ? "#f9f0e7" : "#000000"
    readonly property color seam: theme.light ? "#ded1c5" : "#2b3230"
    readonly property color ink: theme.light ? "#312925" : "#ebece8"
    readonly property color muted: theme.light ? "#766f67" : "#737e7b"
    // The mint is sampled from Dewtype's own icon, with a deeper light-mode tone.
    readonly property color mint: theme.light ? "#1b7464" : "#8fe6d3"
    readonly property color plate: theme.light ? "#e9ddd3" : "#202624"
    readonly property color livePlate: theme.light ? "#d9e9df" : "#102623"
    readonly property int motionMs: stillMode ? 0 : 155

    Rectangle {
        id: housing
        anchors.verticalCenter: parent.verticalCenter
        // No surface resize or focus transfer during the visual morph. Qt paints
        // in logical points and Wayland scales the window for the current output.
        x: edgeInput.leftEdge ? 2 : island.width - width - 2
        width: island.expanded ? island.width - 4 : island.busy ? 17 : 12
        height: island.expanded ? island.height - 4 : island.busy ? 65 : 51
        radius: width / 2
        color: island.shell
        border.color: island.seam
        border.width: 1
        antialiasing: true
        Behavior on width {
            enabled: !stillMode
            NumberAnimation { duration: island.motionMs; easing.type: Easing.OutCubic }
        }
        Behavior on height {
            enabled: !stillMode
            NumberAnimation { duration: island.motionMs; easing.type: Easing.OutCubic }
        }

        Rectangle {
            anchors.centerIn: parent
            width: 2
            height: island.listening && !stillMode ? 10 + 19 * backend.level
                  : island.busy ? 16 : 11
            radius: 1
            color: island.busy ? island.mint : island.muted
            opacity: island.expanded ? 0 : 1
            Behavior on height {
                enabled: !stillMode
                NumberAnimation { duration: 90; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: !stillMode
                NumberAnimation { duration: 80 }
            }
        }
    }

    component Action: AbstractButton {
        id: button
        required property string glyph
        property bool active: false
        property bool soft: false
        width: 37
        height: 37
        hoverEnabled: true
        Accessible.name: text
        background: Rectangle {
            radius: 13
            color: button.active ? island.livePlate
                 : button.hovered || button.down || button.visualFocus || button.soft ? island.plate : "transparent"
            border.width: button.visualFocus ? 1 : 0
            border.color: island.mint
            Behavior on color { enabled: !stillMode; ColorAnimation { duration: 90 } }
        }
        contentItem: Item {
            DewIcon {
                anchors.centerIn: parent
                name: button.glyph
                ink: !button.enabled ? island.muted : button.active ? island.mint : island.ink
            }
        }
    }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        spacing: 5
        visible: opacity > 0
        enabled: island.expanded
        opacity: island.expanded ? 1 : 0
        Behavior on opacity {
            enabled: !stillMode
            NumberAnimation { duration: island.expanded ? 150 : 65; easing.type: Easing.OutCubic }
        }

        Rectangle {
            width: 37
            height: 18
            radius: 9
            color: moveHandle.pressed || moveHandle.containsMouse ? island.plate : "transparent"
            Accessible.name: qsTr("Move Dewtype: drag up or down; right-click to change side")
            Accessible.role: Accessible.Button
            Row {
                anchors.centerIn: parent
                spacing: 3
                Repeater {
                    model: 3
                    Rectangle {
                        width: 3
                        height: 3
                        radius: 1.5
                        color: moveHandle.pressed ? island.mint : island.muted
                    }
                }
            }
            MouseArea {
                id: moveHandle
                objectName: "islandMoveHandle"
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                preventStealing: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property real startY: 0
                property bool leftDrag: false
                onPressed: mouse => {
                    leftDrag = mouse.button === Qt.LeftButton
                    startY = mouse.y
                    island.movingChanged(true)
                }
                // Move only on release, while the pointer grab still refers to
                // the original stable surface. Live layer-shell margin changes
                // would invalidate the local pointer coordinates during a drag.
                onReleased: mouse => {
                    if (leftDrag) edgeInput.moveVertical(mouse.y - startY)
                    else if (mouse.button === Qt.RightButton) edgeInput.switchEdge()
                    leftDrag = false
                    island.movingChanged(false)
                }
                onCanceled: {
                    leftDrag = false
                    island.movingChanged(false)
                }
            }
        }

        Action {
            objectName: "islandTalk"
            active: island.busy
            soft: true
            // The rounded-wave silhouette is the same motif as the app mark.
            glyph: island.listening ? "stop" : island.processing ? "waiting" : "wave"
            text: !packs.installed ? qsTr("Open settings to download a model")
                : island.listening ? qsTr("Finish dictation") : qsTr("Hold to talk")
            enabled: !island.processing
            property bool startedHere: false
            onPressed: {
                if (!packs.installed || island.listening) return
                backend.begin()
                startedHere = island.listening
            }
            onReleased: {
                if (startedHere || island.listening) backend.finish()
                startedHere = false
            }
            onCanceled: { if (startedHere) backend.cancel(); startedHere = false }
            onClicked: { if (!packs.installed) island.settings() }
        }
        Action {
            objectName: "islandPin"
            glyph: "pin"
            active: island.pinned
            text: island.pinned ? qsTr("Unpin Dewtype") : qsTr("Pin Dewtype open")
            onClicked: island.togglePin()
        }
        Action {
            objectName: "islandCopy"
            glyph: "copy"
            text: qsTr("Copy last transcript")
            enabled: backend.transcript.length > 0 && !island.busy
            onClicked: backend.copy()
        }
        Action {
            objectName: "islandSettings"
            // A quiet three-track dial instead of a platform-dependent emoji cog.
            glyph: "sliders"
            text: qsTr("Dewtype settings and transcript")
            onClicked: island.settings()
        }
    }

    // A fixed, narrow edge target remains under the cursor throughout the morph.
    AbstractButton {
        objectName: "edgeTab"
        x: edgeInput.leftEdge ? 0 : island.width - width
        anchors.verticalCenter: parent.verticalCenter
        width: 17
        height: 66
        text: island.pinned ? qsTr("Minimize Dewtype") : qsTr("Pin Dewtype open")
        Accessible.name: text
        Accessible.ignored: island.expanded
        background: Item {}
        onClicked: island.togglePin()
    }
}
