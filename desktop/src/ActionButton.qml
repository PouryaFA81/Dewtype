// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Button {
    id: action
    highlighted: true
    property string glyph: ""
    readonly property color labelInk: !action.enabled ? action.Material.hintTextColor
        : action.highlighted ? theme.accentForeground : (theme.light ? "#312925" : "#ebece8")

    background: Rectangle {
        implicitHeight: 40
        implicitWidth: 84
        radius: height / 2
        color: !action.enabled ? (theme.light ? "#f1e4da" : "#202624")
             : action.highlighted ? theme.accent
             : (theme.light ? "#e9ddd3" : "#202624")
        opacity: action.enabled && action.down ? 0.82 : 1
        border.width: action.visualFocus ? 2 : 0
        border.color: action.labelInk
    }

    contentItem: Item {
        implicitWidth: label.implicitWidth + (glyphIcon.visible ? glyphIcon.implicitWidth + row.spacing : 0)
        implicitHeight: Math.max(label.implicitHeight, glyphIcon.visible ? glyphIcon.implicitHeight : 0)
        RowLayout {
            id: row
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            spacing: 6
            DewIcon {
                id: glyphIcon
                name: action.glyph
                ink: action.labelInk
                visible: name !== ""
                implicitWidth: 18
                implicitHeight: 18
            }
            Text {
                id: label
                Layout.fillWidth: true
                text: action.text
                font: action.font
                color: action.labelInk
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                Accessible.ignored: true
            }
        }
    }
}
