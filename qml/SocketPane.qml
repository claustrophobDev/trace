import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    required property var backend
    required property ThemeTokens colors
    readonly property bool connected: backend.socketState === "connected"
    readonly property bool connecting: backend.socketState === "connecting"

    ColumnLayout {
        anchors.fill: parent
        spacing: 9

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 57
            color: root.colors.panel
            border.color: root.colors.edge
            radius: 10

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 9
                TraceGlyph {
                    symbol: "socket"
                    ink: root.colors.accent
                    Layout.preferredWidth: 19
                    Layout.preferredHeight: 19
                }
                Label { text: "WebSocket"; color: root.colors.text; font.weight: Font.DemiBold }
                LineEdit {
                    id: url
                    colors: root.colors
                    Layout.fillWidth: true
                    enabled: root.backend.socketState === "idle"
                    placeholderText: "wss://api.example.com/socket"
                    font.family: root.colors.monoFamily
                    Accessible.name: "URL WebSocket"
                    onAccepted: root.backend.openSocket(text)
                }
                ActionButton {
                    colors: root.colors
                    kind: root.connected || root.connecting ? "bordered" : "primary"
                    text: root.connected || root.connecting ? "Закрыть" : "Подключиться"
                    onClicked: root.connected || root.connecting ? root.backend.closeSocket() : root.backend.openSocket(url.text)
                }
                Rectangle {
                    Layout.preferredWidth: 6
                    Layout.preferredHeight: 6
                    radius: 3
                    color: root.connected ? root.colors.positive : root.connecting ? root.colors.accent : root.colors.quiet
                    Behavior on color { ColorAnimation { duration: root.colors.motion } }
                }
                Label {
                    Layout.preferredWidth: 98
                    text: root.connected ? "Подключено" : root.connecting ? "Подключение…" : "Отключено"
                    color: root.connected ? root.colors.positive : root.colors.muted
                    font.pixelSize: 12
                }
            }
        }

        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Horizontal
            handle: Item {
                id: split
                implicitWidth: 10
                Rectangle {
                    anchors.centerIn: parent
                    width: 3
                    height: 25
                    radius: 1.5
                    color: split.SplitHandle.pressed ? root.colors.accent : split.SplitHandle.hovered ? root.colors.edgeStrong : root.colors.edge
                    Behavior on color { ColorAnimation { duration: root.colors.fast } }
                }
            }

            Rectangle {
                SplitView.preferredWidth: 370
                SplitView.minimumWidth: 230
                color: root.colors.panel
                border.color: root.colors.edge
                radius: 10

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 13
                    spacing: 8
                    Label { text: "Сообщение"; color: root.colors.text; font.pixelSize: 16; font.weight: Font.DemiBold }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        EditorArea {
                            id: outgoing
                            colors: root.colors
                            placeholderText: "Текст для отправки"
                            wrapMode: TextEdit.Wrap
                        }
                    }
                    ActionButton {
                        colors: root.colors
                        glyph: "send"
                        kind: "primary"
                        Layout.alignment: Qt.AlignRight
                        text: "Отправить"
                        enabled: root.connected && outgoing.text.length > 0
                        onClicked: root.backend.sendSocket(outgoing.text)
                    }
                }
            }

            Rectangle {
                SplitView.fillWidth: true
                SplitView.minimumWidth: 310
                color: root.colors.panel
                border.color: root.colors.edge
                radius: 10

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 13
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Журнал событий"; color: root.colors.text; font.pixelSize: 16; font.weight: Font.DemiBold }
                        Item { Layout.fillWidth: true }
                        ActionButton { colors: root.colors; text: "Очистить"; enabled: events.count > 0; onClicked: root.backend.clearSocketEvents() }
                    }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.colors.edge }

                    ListView {
                        id: events
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: root.backend.socketEvents
                        ScrollBar.vertical: ScrollBar {}
                        spacing: 5
                        delegate: Rectangle {
                            id: eventRow
                            required property var modelData
                            color: root.colors.editor
                            border.color: root.colors.edge
                            radius: 6
                            width: events.width
                            height: eventData.implicitHeight + 16
                            ColumnLayout {
                                id: eventData
                                anchors.top: parent.top
                                anchors.topMargin: 8
                                width: parent.width - 20
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                spacing: 3
                                RowLayout {
                                    Label { text: eventRow.modelData.time; color: root.colors.quiet; font.family: root.colors.monoFamily; font.pixelSize: 11 }
                                    Label {
                                        text: eventRow.modelData.kind
                                        color: text === "error" ? root.colors.negative
                                            : text === "out" ? root.colors.accent : root.colors.info
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 11
                                    }
                                }
                                TextEdit {
                                    Layout.fillWidth: true
                                    text: eventRow.modelData.text
                                    color: root.colors.text
                                    font.family: root.colors.monoFamily
                                    font.pixelSize: 12
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.WrapAnywhere
                                    textFormat: TextEdit.PlainText
                                }
                            }
                        }
                        Label { anchors.centerIn: parent; visible: events.count === 0; text: "Событий пока нет"; color: root.colors.muted }
                    }
                }
            }
        }
    }
}
