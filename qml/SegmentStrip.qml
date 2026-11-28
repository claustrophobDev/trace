import QtQuick
import QtQuick.Controls

Control {
    id: strip
    required property ThemeTokens colors
    required property var labels
    property int currentIndex: 0
    signal selected(int index)

    readonly property real segmentWidth: labels.length > 0 ? (width - padding * 2) / labels.length : 0
    implicitHeight: 36
    padding: 3

    background: Rectangle {
        radius: 8
        color: strip.colors.editor
        border.color: strip.colors.edge

        Rectangle {
            x: strip.padding + strip.segmentWidth * Math.max(0, strip.currentIndex)
            y: strip.padding
            width: strip.segmentWidth
            height: parent.height - strip.padding * 2
            radius: 6
            color: strip.colors.selected
            border.color: strip.colors.edgeStrong
            Behavior on x { NumberAnimation { duration: strip.colors.motion; easing.type: Easing.OutCubic } }
        }
    }

    contentItem: Row {
        Repeater {
            model: strip.labels
            delegate: Button {
                id: segment
                required property string modelData
                required property int index
                readonly property bool chosen: strip.currentIndex === index
                width: strip.segmentWidth
                height: strip.availableHeight
                padding: 3
                hoverEnabled: true
                text: modelData
                onClicked: strip.selected(index)
                background: Rectangle {
                    radius: 6
                    color: segment.hovered && !segment.chosen ? strip.colors.hover : "transparent"
                    border.width: segment.activeFocus ? 1 : 0
                    border.color: strip.colors.accent
                    Behavior on color { ColorAnimation { duration: strip.colors.fast } }
                }
                contentItem: Text {
                    text: segment.text
                    font.pixelSize: 12
                    font.weight: segment.chosen ? Font.DemiBold : Font.Medium
                    color: segment.chosen ? strip.colors.accent : strip.colors.muted
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
            }
        }
    }
}
