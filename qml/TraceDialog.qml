import QtQuick
import QtQuick.Controls

Dialog {
    id: dialog
    required property ThemeTokens colors

    padding: 15
    background: Rectangle {
        radius: 11
        color: dialog.colors.panel
        border.color: dialog.colors.edgeStrong
    }
    header: Label {
        padding: 15
        bottomPadding: 8
        color: dialog.colors.text
        text: dialog.title
        textFormat: Text.PlainText
        font.pixelSize: 16
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: dialog.colors.motion; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.98; to: 1; duration: dialog.colors.motion; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: dialog.colors.fast }
    }
}
