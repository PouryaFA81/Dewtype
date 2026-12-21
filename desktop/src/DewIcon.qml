// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Shapes

Item {
    id: icon
    required property string name
    required property color ink
    implicitWidth: 24
    implicitHeight: 24
    Accessible.ignored: true

    Shape {
        width: 24
        height: 24
        anchors.centerIn: parent
        scale: Math.min(icon.width, icon.height) / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: 1.65
            strokeColor: icon.ink
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: {
                    switch (icon.name) {
                    case "wave": return "M5 11 V13 M8.5 8 V16 M12 5.5 V18.5 M15.5 8 V16 M19 11 V13"
                    case "stop": return "M9 8 H15 Q16 8 16 9 V15 Q16 16 15 16 H9 Q8 16 8 15 V9 Q8 8 9 8 Z"
                    case "waiting": return "M6 12 H6.1 M12 12 H12.1 M18 12 H18.1"
                    case "pin": return "M9 4 H15 M10 4 V9 L7 12 V14 H17 V12 L14 9 V4 M12 14 V20"
                    case "copy": return "M9 7 H17 Q19 7 19 9 V17 Q19 19 17 19 H9 Q7 19 7 17 V9 Q7 7 9 7 Z M5 15 V7 Q5 5 7 5 H15"
                    case "sliders": return "M5 6 H10 M14 6 H19 M10 4 V8 M5 12 H14 M18 12 H19 M14 10 V14 M5 18 H8 M12 18 H19 M8 16 V20"
                    case "folder": return "M6 6 H10 L12 8 H17 Q19 8 19 10 V16 Q19 18 17 18 H7 Q5 18 5 16 V8 Q5 6 6 6 Z"
                    case "export": return "M12 4 V15 M8 11 L12 15 L16 11 M5 15 V18 Q5 20 7 20 H17 Q19 20 19 18 V15"
                    default: return ""
                    }
                }
            }
        }
    }
}
