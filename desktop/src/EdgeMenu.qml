import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

Item {
    id: island
    required property bool expanded
    required property bool pinned
    required property bool listening
    required property bool processing
    signal togglePin
    signal settings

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
        x: leftEdge ? 2 : island.width - width - 2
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
        required property string outline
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
            Shape {
                anchors.centerIn: parent
                width: 24
                height: 24
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: 1.65
                    strokeColor: !button.enabled ? island.muted : button.active ? island.mint : island.ink
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: button.outline }
                }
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

        Action {
            objectName: "islandTalk"
            active: island.busy
            soft: true
            // The rounded-wave silhouette is the same motif as the app mark.
            outline: island.listening ? "M9 8 H15 Q16 8 16 9 V15 Q16 16 15 16 H9 Q8 16 8 15 V9 Q8 8 9 8 Z"
                : island.processing ? "M6 12 H6.1 M12 12 H12.1 M18 12 H18.1"
                : "M5 11 V13 M8.5 8 V16 M12 5.5 V18.5 M15.5 8 V16 M19 11 V13"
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
            outline: "M9 4 H15 M10 4 V9 L7 12 V14 H17 V12 L14 9 V4 M12 14 V20"
            active: island.pinned
            text: island.pinned ? qsTr("Unpin Dewtype") : qsTr("Pin Dewtype open")
            onClicked: island.togglePin()
        }
        Action {
            objectName: "islandCopy"
            outline: "M9 7 H17 Q19 7 19 9 V17 Q19 19 17 19 H9 Q7 19 7 17 V9 Q7 7 9 7 Z M5 15 V7 Q5 5 7 5 H15"
            text: qsTr("Copy last transcript")
            enabled: backend.transcript.length > 0 && !island.busy
            onClicked: backend.copy()
        }
        Action {
            objectName: "islandSettings"
            // A quiet three-track dial instead of a platform-dependent emoji cog.
            outline: "M5 6 H10 M14 6 H19 M10 4 V8 M5 12 H14 M18 12 H19 M14 10 V14 M5 18 H8 M12 18 H19 M8 16 V20"
            text: qsTr("Dewtype settings and transcript")
            onClicked: island.settings()
        }
    }

    // A fixed, narrow edge target remains under the cursor throughout the morph.
    AbstractButton {
        objectName: "edgeTab"
        x: leftEdge ? 0 : island.width - width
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
