import QtQuick
import QtQuick.Layouts

StackLayout {
    id: stack
    required property ThemeTokens colors
    property bool ready: false
    Component.onCompleted: ready = true

    transform: Translate { id: offset }
    onCurrentIndexChanged: {
        if (ready)
            enter.restart()
    }

    ParallelAnimation {
        id: enter
        NumberAnimation { target: stack; property: "opacity"; from: 0.55; to: 1; duration: stack.colors.motion; easing.type: Easing.OutCubic }
        NumberAnimation { target: offset; property: "y"; from: 4; to: 0; duration: stack.colors.motion; easing.type: Easing.OutCubic }
    }
}
