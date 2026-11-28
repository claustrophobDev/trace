import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import TraceApp

Rectangle {
    id: root
    required property var backend
    required property ThemeTokens colors
    readonly property var reply: backend.response
    readonly property int statusCode: reply.status ?? 0
    readonly property color statusInk: statusCode >= 400 ? colors.negative : statusCode >= 300 ? colors.warm : colors.positive
    color: colors.panel
    border.color: colors.edge
    radius: 10

    function sizeLabel(bytes) {
        if (bytes >= 1048576)
            return (bytes / 1048576).toFixed(1) + " МиБ"
        if (bytes >= 1024)
            return (bytes / 1024).toFixed(1) + " КиБ"
        return bytes + " Б"
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 13
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 11
            Label { text: "Ответ"; color: root.colors.text; font.weight: Font.DemiBold; font.pixelSize: 16 }

            Rectangle {
                visible: root.statusCode > 0
                implicitWidth: codeLabel.implicitWidth + 14
                implicitHeight: 24
                radius: 5
                color: Qt.rgba(root.statusInk.r, root.statusInk.g, root.statusInk.b, 0.12)
                Label {
                    id: codeLabel
                    anchors.centerIn: parent
                    text: "HTTP " + root.statusCode
                    color: root.statusInk
                    font.family: root.colors.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
            Label {
                text: root.backend.busy ? "Ожидание ответа…" : (root.reply.ms ?? 0) + " мс"
                visible: root.backend.busy || root.reply.ms !== undefined
                color: root.colors.muted
                font.pixelSize: 12
            }
            Label {
                text: root.sizeLabel(root.reply.bytes ?? 0)
                visible: root.reply.bytes !== undefined
                color: root.colors.muted
                font.pixelSize: 12
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                colors: root.colors
                glyph: "download"
                text: "Сохранить ответ"
                enabled: root.reply.canSave ?? false
                onClicked: savePicker.open()
            }
        }

        Label {
            text: root.reply.error ?? ""
            textFormat: Text.PlainText
            visible: text.length > 0
            color: root.colors.negative
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 36

            SegmentStrip {
                id: tabs
                colors: root.colors
                labels: ["Тело", "Заголовки", "Проверки"]
                width: 325
                height: 36
                onSelected: index => currentIndex = index
            }

            Label {
                anchors.right: parent.right
                anchors.left: tabs.right
                anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignRight
                visible: tabs.currentIndex === 0 && (root.reply.truncated ?? false)
                text: "Предпросмотр ограничен. Полный ответ доступен для сохранения."
                color: root.colors.warm
                elide: Text.ElideRight
                font.pixelSize: 11
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            AnimatedStack {
                colors: root.colors
                currentIndex: tabs.currentIndex
                anchors.fill: parent

                Item {
                    ScrollView {
                        anchors.fill: parent
                        clip: true
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        EditorArea {
                            id: responseText
                            colors: root.colors
                            text: root.reply.body ?? ""
                            readOnly: true
                            wrapMode: TextEdit.WrapAnywhere
                            Accessible.name: "Тело ответа"
                        }
                        ResponseHighlighter {
                            target: responseText.textDocument
                            kind: root.reply.format ?? "text"
                            dark: root.colors.dark
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: 9
                        visible: responseText.text.length === 0
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 40
                            height: 40
                            radius: 8
                            color: root.colors.surface
                            border.color: root.colors.edge
                            TraceGlyph { anchors.centerIn: parent; symbol: "response"; ink: root.colors.accent }
                        }
                        Label {
                            text: root.backend.busy ? "Запрос выполняется" : root.statusCode > 0
                                ? "Тело ответа пусто" : "Отправьте запрос, чтобы увидеть ответ"
                            color: root.colors.muted
                            font.pixelSize: 12
                        }
                    }
                }

                ScrollView {
                    clip: true
                    EditorArea {
                        colors: root.colors
                        text: root.reply.headers ?? ""
                        placeholderText: "Заголовки ответа"
                        readOnly: true
                        wrapMode: TextEdit.Wrap
                    }
                }

                Rectangle {
                    color: root.colors.editor
                    border.color: root.colors.edge
                    radius: 7
                    ListView {
                        id: checks
                        anchors.fill: parent
                        anchors.margins: 5
                        clip: true
                        spacing: 3
                        model: root.reply.checks ?? []
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Rectangle {
                            id: check
                            required property var modelData
                            width: checks.width
                            height: 30
                            radius: 4
                            color: root.colors.surface
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                Label { text: check.modelData.label; color: root.colors.text; Layout.fillWidth: true }
                                Label {
                                    text: check.modelData.passed ? "Пройдена" : "Не пройдена"
                                    color: check.modelData.passed ? root.colors.positive : root.colors.negative
                                }
                            }
                        }
                        Label { anchors.centerIn: parent; visible: checks.count === 0; text: "Нет выполненных проверок"; color: root.colors.muted }
                    }
                }
            }

            Item {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 5
                anchors.rightMargin: 5
                height: 2
                clip: true
                visible: root.backend.busy

                Rectangle {
                    id: pulse
                    width: Math.min(135, parent.width / 3)
                    height: 2
                    radius: 1
                    color: root.colors.accent

                    NumberAnimation on x {
                        from: -pulse.width
                        to: pulse.parent.width
                        duration: 1050
                        loops: Animation.Infinite
                        easing.type: Easing.InOutSine
                        running: root.backend.busy && root.visible
                    }
                }
            }
        }
    }

    Native.FileDialog {
        id: savePicker
        title: "Куда сохранить ответ"
        fileMode: Native.FileDialog.SaveFile
        nameFilters: ["Все файлы (*)"]
        onAccepted: root.backend.saveResponse(selectedFile)
    }
}
