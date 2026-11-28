import QtQuick
import QtQuick.Controls

TextField {
    id: field
    required property ThemeTokens colors
    property string glyph: ""

    implicitHeight: 36
    topPadding: 6
    bottomPadding: 6
    leftPadding: glyph.length > 0 ? 33 : 10
    rightPadding: 10
    selectByMouse: true
    hoverEnabled: true
    font.pixelSize: 13
    color: colors.text
    placeholderTextColor: colors.quiet
    selectionColor: colors.selected
    selectedTextColor: colors.text

    background: Rectangle {
        radius: 7
        color: field.colors.editor
        border.color: field.activeFocus ? field.colors.accent : field.hovered ? field.colors.edgeStrong : field.colors.edge
        Behavior on border.color { ColorAnimation { duration: field.colors.fast } }

        TraceGlyph {
            visible: field.glyph.length > 0
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            symbol: field.glyph
            ink: field.activeFocus ? field.colors.accent : field.colors.quiet
        }
    }
}
