import QtQuick
import QtQuick.Controls

TextArea {
    id: area
    required property ThemeTokens colors

    padding: 11
    selectByMouse: true
    textFormat: TextEdit.PlainText
    font.family: colors.monoFamily
    font.pixelSize: 12
    color: colors.text
    placeholderTextColor: colors.quiet
    selectionColor: colors.selected
    selectedTextColor: colors.text

    background: Rectangle {
        radius: 7
        color: area.colors.editor
        border.color: area.activeFocus && !area.readOnly ? area.colors.accent : area.colors.edge
        Behavior on border.color { ColorAnimation { duration: area.colors.fast } }
    }
}
