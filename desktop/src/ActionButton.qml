// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Button {
    id: action
    highlighted: true
    contentItem: Text {
        text: action.text
        font: action.font
        color: !action.enabled ? action.Material.hintTextColor
              : action.highlighted ? theme.accentForeground : action.Material.foreground
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        Accessible.ignored: true
    }
}
