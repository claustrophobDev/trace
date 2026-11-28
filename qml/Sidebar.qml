import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

Rectangle {
    id: root
    required property var backend
    required property ThemeTokens colors
    color: colors.panel
    border.color: colors.edge
    radius: 10
    property string nameAction: ""
    property bool includeSecrets: false

    function focusSearch() {
        listTabs.currentIndex = 0
        searchBox.forceActiveFocus()
        searchBox.selectAll()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 11
        spacing: 9

        SegmentStrip {
            id: listTabs
            colors: root.colors
            labels: ["Коллекции", "История"]
            Layout.fillWidth: true
            onSelected: index => currentIndex = index
        }

        AnimatedStack {
            colors: root.colors
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: listTabs.currentIndex

            ColumnLayout {
                spacing: 7
                LineEdit {
                    id: searchBox
                    colors: root.colors
                    glyph: "search"
                    Layout.fillWidth: true
                    placeholderText: "Поиск запросов"
                    Accessible.name: "Поиск по коллекциям"
                    onTextEdited: root.backend.search(text)
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    ActionButton {
                        colors: root.colors
                        glyph: "add"
                        text: "Коллекция"
                        enabled: root.backend.storageReady
                        onClicked: { root.nameAction = "collection"; nameDialog.open() }
                    }
                    Item { Layout.fillWidth: true }
                    ActionButton {
                        colors: root.colors
                        glyph: "folder"
                        Layout.preferredWidth: 32
                        enabled: root.backend.storageReady && root.backend.selectedNode.length > 0
                        Accessible.name: "Новая папка"
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: Accessible.name
                        onClicked: { root.nameAction = "folder"; nameDialog.open() }
                    }
                    ActionButton {
                        colors: root.colors
                        text: "⋯"
                        Layout.preferredWidth: 29
                        enabled: root.backend.selectedNode.length > 0
                        Accessible.name: "Действия с выбранным элементом"
                        onClicked: nodeMenu.open()
                        Menu {
                            id: nodeMenu
                            MenuItem { text: "Переименовать…"; onTriggered: { root.nameAction = "rename"; nameDialog.open() } }
                            MenuItem { text: "Удалить…"; onTriggered: deleteDialog.open() }
                        }
                    }
                }

                ListView {
                    id: tree
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 2
                    model: root.backend.tree
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        id: node
                        required property var modelData
                        readonly property bool selected: modelData.id === root.backend.selectedNode
                        width: tree.width
                        height: 34
                        radius: 6
                        color: selected ? root.colors.selected : line.containsMouse ? root.colors.hover : "transparent"
                        border.color: selected ? root.colors.edgeStrong : "transparent"
                        Behavior on color { ColorAnimation { duration: root.colors.fast } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 5 + Math.min(7, node.modelData.depth) * 12
                            anchors.rightMargin: 8
                            spacing: 5
                            ActionButton {
                                colors: root.colors
                                visible: node.modelData.folder
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 25
                                glyphSize: 13
                                glyph: node.modelData.expanded ? "down" : "right"
                                Accessible.name: node.modelData.expanded ? "Свернуть" : "Развернуть"
                                onClicked: root.backend.toggleFolder(node.modelData.id)
                            }
                            Label {
                                visible: !node.modelData.folder
                                Layout.preferredWidth: 40
                                text: node.modelData.method ?? ""
                                color: root.colors.methodColor(text)
                                font.family: root.colors.monoFamily
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Label {
                                    anchors.fill: parent
                                    verticalAlignment: Text.AlignVCenter
                                    text: node.modelData.label
                                    textFormat: Text.PlainText
                                    color: root.colors.text
                                    elide: Text.ElideRight
                                    font.weight: node.modelData.folder ? Font.DemiBold : Font.Normal
                                }
                                MouseArea {
                                    id: line
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.backend.openNode(node.modelData.id)
                                    onDoubleClicked: {
                                        if (node.modelData.folder)
                                            root.backend.toggleFolder(node.modelData.id)
                                    }
                                }
                            }
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 24
                        spacing: 9
                        visible: tree.count === 0
                        TraceGlyph {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 23
                            height: 23
                            symbol: searchBox.text.length > 0 ? "search" : "folder"
                            ink: root.colors.quiet
                        }
                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            color: root.colors.muted
                            font.pixelSize: 12
                            text: searchBox.text.length > 0 ? "Запросов не найдено" : "Создайте коллекцию или сохраните запрос"
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.colors.edge }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    ActionButton { colors: root.colors; text: "Импорт…"; enabled: root.backend.storageReady; onClicked: importPicker.open() }
                    ActionButton {
                        colors: root.colors
                        text: "Экспорт…"
                        enabled: root.backend.storageReady && root.backend.selectedNode.length > 0
                        onClicked: exportOptions.open()
                    }
                }
            }

            ColumnLayout {
                spacing: 5
                ListView {
                    id: history
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.backend.history
                    spacing: 4
                    ScrollBar.vertical: ScrollBar {}
                    delegate: ItemDelegate {
                        id: entry
                        required property var modelData
                        required property int index
                        width: history.width
                        height: 67
                        padding: 7
                        hoverEnabled: true
                        onClicked: root.backend.openHistory(index)
                        background: Rectangle {
                            radius: 6
                            color: entry.hovered ? root.colors.hover : root.colors.editor
                            border.color: entry.activeFocus ? root.colors.accent : root.colors.edge
                            Behavior on color { ColorAnimation { duration: root.colors.fast } }
                        }
                        contentItem: ColumnLayout {
                            spacing: 2
                            RowLayout {
                                Label { text: entry.modelData.method; color: root.colors.methodColor(text); font.weight: Font.DemiBold; font.pixelSize: 11 }
                                Label { text: entry.modelData.status > 0 ? entry.modelData.status.toString() : "—"; color: root.colors.text; font.pixelSize: 11 }
                                Item { Layout.fillWidth: true }
                                Label { text: entry.modelData.ms + " мс"; color: root.colors.muted; font.pixelSize: 11 }
                            }
                            Label { text: entry.modelData.origin; textFormat: Text.PlainText; color: root.colors.text; elide: Text.ElideRight; Layout.fillWidth: true }
                            Label {
                                text: Qt.formatDateTime(new Date(entry.modelData.time), "dd.MM  HH:mm:ss")
                                color: root.colors.quiet
                                font.pixelSize: 10
                            }
                        }
                    }
                    Label { anchors.centerIn: parent; text: "История пуста"; visible: history.count === 0; color: root.colors.muted }
                }
                ActionButton { colors: root.colors; text: "Очистить историю…"; enabled: history.count > 0; onClicked: clearHistory.open() }
            }
        }
    }

    TraceDialog {
        id: nameDialog
        colors: root.colors
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        modal: true
        title: root.nameAction === "rename" ? "Переименовать" : root.nameAction === "folder" ? "Новая папка" : "Новая коллекция"
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            nodeName.text = root.nameAction === "rename" ? root.backend.selectedName : ""
            nodeName.forceActiveFocus()
            nodeName.selectAll()
        }
        onAccepted: {
            if (root.nameAction === "rename")
                root.backend.renameSelected(nodeName.text)
            else
                root.backend.createFolder(nodeName.text, root.nameAction === "collection")
        }
        contentItem: LineEdit {
            id: nodeName
            colors: root.colors
            placeholderText: "Название"
            maximumLength: 160
            onAccepted: nameDialog.accept()
        }
    }

    TraceDialog {
        id: deleteDialog
        colors: root.colors
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 370
        modal: true
        title: "Удалить выбранный элемент?"
        standardButtons: Dialog.Yes | Dialog.No
        contentItem: Label { wrapMode: Text.Wrap; textFormat: Text.PlainText; text: root.backend.selectedName + "\nВложенные элементы также будут удалены." }
        onAccepted: root.backend.removeSelected()
    }

    TraceDialog {
        id: clearHistory
        colors: root.colors
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: "Очистить историю запросов?"
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: root.backend.clearHistory()
    }

    Native.FileDialog {
        id: importPicker
        title: "Импорт коллекции Trace"
        nameFilters: ["Коллекции Trace (*.json)", "Все файлы (*)"]
        onAccepted: root.backend.importCollection(selectedFile)
    }

    TraceDialog {
        id: exportOptions
        colors: root.colors
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: "Экспорт коллекции"
        width: 380
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: secretExport.checked = false
        onAccepted: { root.includeSecrets = secretExport.checked; exportPicker.open() }
        contentItem: CheckBox { id: secretExport; text: "Включить учётные данные и секретные поля" }
    }
    Native.FileDialog {
        id: exportPicker
        title: "Куда сохранить коллекцию"
        fileMode: Native.FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["Коллекции Trace (*.json)"]
        onAccepted: root.backend.exportCollection(selectedFile, root.includeSecrets)
    }
}
