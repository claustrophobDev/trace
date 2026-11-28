import QtQuick
import QtQuick.Controls

ComboBox {
    id: selector
    required property ThemeTokens colors
    property color ink: colors.text

    implicitHeight: 36
    hoverEnabled: true
    leftPadding: 10
    rightPadding: 31
    topPadding: 5
    bottomPadding: 5
    font.pixelSize: 12

    background: Rectangle {
        radius: 7
        color: selector.down ? selector.colors.hover : selector.colors.editor
        border.color: selector.activeFocus ? selector.colors.accent
            : selector.hovered ? selector.colors.edgeStrong : selector.colors.edge
        Behavior on color {
            enabled: !selector.colors.changingTheme
            ColorAnimation { duration: selector.colors.fast }
        }
        Behavior on border.color { ColorAnimation { duration: selector.colors.fast } }
    }

    indicator: TraceGlyph {
        x: selector.width - width - 8
        y: (selector.height - height) / 2
        symbol: "down"
        ink: selector.colors.quiet
        rotation: selector.popup.visible ? 180 : 0
        Behavior on rotation { NumberAnimation { duration: selector.colors.motion; easing.type: Easing.OutCubic } }
    }

    contentItem: Text {
        text: selector.displayText
        textFormat: Text.PlainText
        color: selector.ink
        font: selector.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
