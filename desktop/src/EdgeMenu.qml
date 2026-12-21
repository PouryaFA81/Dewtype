import QtQuick
import QtQuick.Controls

Item {
    id: strip
    required property bool expanded
    required property bool pinned
    required property bool listening
    required property bool processing
    signal togglePin
    signal settings
    readonly property color surface: theme.light ? "#f9efe5" : "#000000"
    readonly property color ink: theme.light ? "#252021" : "#f8f3ec"
    readonly property color softInk: theme.light ? "#504545" : "#ded6ce"
    readonly property color ringTrack: theme.light ? "#dfcfc8" : "#393638"
    readonly property color amber: theme.light ? "#a43e12" : "#ff8c53"
    readonly property color mint: theme.light ? "#087758" : "#65e7b6"
    readonly property color lemon: theme.light ? "#716600" : "#e9e256"

    Canvas {
        id: contour
        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: 336
        visible: strip.expanded
        onVisibleChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (leftEdge) { ctx.translate(width, 0); ctx.scale(-1, 1) }
            ctx.fillStyle = strip.surface
            ctx.beginPath()
            ctx.moveTo(width, 0)
            ctx.bezierCurveTo(width - 3, 57, 25, 22, 6, 64)
            ctx.quadraticCurveTo(2, 75, 2, 86)
            ctx.lineTo(2, 270)
            ctx.bezierCurveTo(2, 318, width - 12, 291, width, height)
            ctx.closePath()
            ctx.fill()
        }
        Connections { target: strip; function onSurfaceChanged() { contour.requestPaint() } }
    }

    component Ring: AbstractButton {
        id: ring
        width: 62
        height: 62
        required property string glyph
        required property color accent
        property real fraction: 0.65
        property bool active: false
        Accessible.name: text
        hoverEnabled: true
        background: Canvas {
            id: dial
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const mid = width / 2
                ctx.beginPath()
                ctx.arc(mid, mid, mid - 4, 0, 2 * Math.PI)
                ctx.fillStyle = ring.down || ring.hovered ? strip.ringTrack
                    : theme.light ? "#efe3da" : "#1c1a1b"
                ctx.fill()
                ctx.strokeStyle = strip.ringTrack
                ctx.lineWidth = 3
                ctx.stroke()
                ctx.beginPath()
                const start = -Math.PI / 2
                ctx.arc(mid, mid, mid - 4, start, start + ring.fraction * 2 * Math.PI)
                ctx.strokeStyle = ring.enabled ? ring.accent : Qt.rgba(ring.accent.r, ring.accent.g, ring.accent.b, 0.36)
                ctx.lineCap = "round"
                ctx.lineWidth = ring.active ? 4 : 3
                ctx.stroke()
            }
            Connections {
                target: ring
                function onDownChanged() { dial.requestPaint() }
                function onHoveredChanged() { dial.requestPaint() }
                function onEnabledChanged() { dial.requestPaint() }
                function onFractionChanged() { dial.requestPaint() }
                function onActiveChanged() { dial.requestPaint() }
                function onAccentChanged() { dial.requestPaint() }
            }
            Connections { target: strip; function onSurfaceChanged() { dial.requestPaint() } }
        }
        contentItem: Text {
            text: ring.glyph
            color: strip.ink
            font.pixelSize: 28
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        ToolTip.visible: hovered
        ToolTip.delay: 650
        ToolTip.text: text
    }

    Column {
        id: controls
        visible: strip.expanded
        x: (parent.width - width) / 2
        y: 53
        width: 76
        spacing: 11
        Column {
            width: parent.width; spacing: 4
            Ring {
                anchors.horizontalCenter: parent.horizontalCenter
                glyph: strip.listening ? "■" : "◉"
                accent: strip.amber
                fraction: strip.listening ? Math.max(0.12, backend.level) : 0.73
                active: strip.listening
                text: !packs.installed ? qsTr("Open settings to download a model")
                      : strip.listening ? qsTr("Finish dictation") : qsTr("Hold to talk")
                onPressed: {
                    if (!packs.installed || strip.processing || strip.listening) return
                    backend.begin()
                    startedHere = strip.listening
                }
                onReleased: {
                    if (startedHere) backend.finish()
                    else if (strip.listening) backend.finish()
                    startedHere = false
                }
                onCanceled: { if (startedHere) backend.cancel(); startedHere = false }
                onClicked: { if (!packs.installed) strip.settings() }
                property bool startedHere: false
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: strip.listening ? qsTr("Listening") : strip.processing ? qsTr("Working") : qsTr("Talk")
                color: strip.ink
                font.pixelSize: 13
            }
        }
        Column {
            width: parent.width; spacing: 4
            Ring {
                anchors.horizontalCenter: parent.horizontalCenter
                glyph: strip.pinned ? "◆" : "◇"
                accent: strip.mint
                fraction: strip.pinned ? 0.95 : 0.44
                text: strip.pinned ? qsTr("Minimize Dewtype") : qsTr("Pin Dewtype open")
                onClicked: strip.togglePin()
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: strip.pinned ? qsTr("Pinned") : qsTr("Pin")
                color: strip.ink
                font.pixelSize: 13
            }
        }
        Column {
            width: parent.width; spacing: 4
            Ring {
                anchors.horizontalCenter: parent.horizontalCenter
                glyph: "⧉"
                accent: strip.lemon
                fraction: 0.29
                text: qsTr("Copy last transcript")
                enabled: backend.transcript.length > 0 && !strip.listening && !strip.processing
                onClicked: backend.copy()
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Copy")
                color: strip.softInk
                font.pixelSize: 13
            }
        }
    }

    AbstractButton {
        id: gear
        visible: strip.expanded
        width: 64; height: 64
        anchors.horizontalCenter: parent.horizontalCenter
        y: 341
        text: qsTr("Dewtype settings and transcript")
        Accessible.name: text
        onClicked: strip.settings()
        hoverEnabled: true
        ToolTip.visible: hovered
        ToolTip.delay: 650
        ToolTip.text: text
        background: Rectangle {
            radius: width / 2
            color: gear.hovered ? strip.ringTrack : strip.surface
        }
        contentItem: Text {
            text: "⚙︎"
            color: strip.ink
            font.pixelSize: 35
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // This little pull-tab is never reparented or moved on hover.
    AbstractButton {
        id: tab
        objectName: "edgeTab"
        x: leftEdge ? 0 : strip.width - width
        anchors.verticalCenter: parent.verticalCenter
        width: 28; height: 72
        text: strip.pinned ? qsTr("Minimize Dewtype") : qsTr("Pin Dewtype open")
        Accessible.name: text
        onClicked: strip.togglePin()
        background: Rectangle {
            color: strip.expanded ? "transparent" : strip.surface
            radius: 12
            border.width: strip.expanded ? 0 : 1
            border.color: strip.ringTrack
        }
        contentItem: Text {
            text: strip.listening ? "●" : strip.processing ? "◌" : "⋮"
            color: strip.listening || strip.processing ? strip.amber : strip.ink
            font.pixelSize: 18
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
}
