import QtQuick
import QtQuick.Controls

Button {
    id: control
    required property ThemeTokens colors
    property string glyph: ""
    property string kind: "quiet"
    property int glyphSize: 15

    readonly property bool primary: kind === "primary"
    readonly property bool framed: kind === "bordered"
    readonly property color ink: !enabled ? colors.quiet : primary ? colors.actionText
        : checked ? colors.accent : hovered ? colors.text : colors.muted

    hoverEnabled: true
    implicitHeight: 34
    leftPadding: text.length > 0 ? 10 : 6
    rightPadding: leftPadding
    topPadding: 5
    bottomPadding: 5
    font.pixelSize: 12
    font.weight: primary || checked ? Font.DemiBold : Font.Medium
    Accessible.name: text
    opacity: enabled ? 1 : 0.48
    scale: down ? 0.97 : 1

    Behavior on opacity { NumberAnimation { duration: control.colors.fast } }
    Behavior on scale { NumberAnimation { duration: control.colors.fast; easing.type: Easing.OutCubic } }

    background: Rectangle {
        radius: 7
        color: control.primary ? (control.down || control.hovered ? control.colors.actionHover : control.colors.action)
            : control.checked ? control.colors.selected
            : control.down || control.hovered ? control.colors.hover
            : control.framed ? control.colors.surface : "transparent"
        border.width: control.activeFocus || control.framed ? 1 : 0
        border.color: control.activeFocus ? control.colors.accent : control.colors.edge

        Behavior on color {
            enabled: !control.colors.changingTheme
            ColorAnimation { duration: control.colors.fast }
        }
    }

    contentItem: Item {
        implicitWidth: mark.width + buttonText.implicitWidth + (mark.visible && buttonText.visible ? 6 : 0)
        implicitHeight: Math.max(mark.height, buttonText.implicitHeight)
        Row {
            anchors.centerIn: parent
            spacing: mark.visible && buttonText.visible ? 6 : 0
            TraceGlyph {
                id: mark
                visible: control.glyph.length > 0
                width: visible ? control.glyphSize : 0
                height: width
                anchors.verticalCenter: parent.verticalCenter
                symbol: control.glyph
                ink: control.ink
            }
            Text {
                id: buttonText
                visible: control.text.length > 0
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                textFormat: Text.PlainText
                color: control.ink
                font: control.font
            }
        }
    }
}
