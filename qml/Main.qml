import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    required property var backend
    property int pageIndex: 0
    property bool socketLoaded: false
    onPageIndexChanged: { if (pageIndex === 1) socketLoaded = true }

    title: "Trace"
    width: 1280
    height: 820
    minimumWidth: 920
    minimumHeight: 640
    visible: true
    color: theme.window
    font.pixelSize: 13

    ThemeTokens { id: theme }

    palette.window: theme.window
    palette.base: theme.editor
    palette.alternateBase: theme.surface
    palette.button: theme.surface
    palette.buttonText: theme.text
    palette.text: theme.text
    palette.windowText: theme.text
    palette.highlight: theme.selected
    palette.highlightedText: theme.text
    palette.placeholderText: theme.quiet
    palette.mid: theme.edge
    palette.light: theme.hover
    palette.dark: theme.edge
    palette.toolTipBase: theme.panel
    palette.toolTipText: theme.text

    header: Rectangle {
        height: 56
        color: theme.panel
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.edge }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 15
            spacing: 8

            Rectangle {
                Layout.preferredWidth: 31
                Layout.preferredHeight: 31
                radius: 8
                color: theme.selected
                TraceGlyph { anchors.centerIn: parent; width: 19; height: 19; symbol: "trace"; ink: theme.accent }
            }
            Label { text: "Trace"; color: theme.text; font.pixelSize: 21; font.weight: Font.DemiBold; Layout.rightMargin: 13 }
            SegmentStrip {
                colors: theme
                labels: ["HTTP", "WebSocket"]
                Layout.preferredWidth: 185
                currentIndex: window.pageIndex
                onSelected: index => window.pageIndex = index
            }
            Item { Layout.fillWidth: true }
            TraceCombo {
                colors: theme
                Layout.preferredWidth: 169
                model: window.backend.environmentNames
                currentIndex: window.backend.environmentIndex
                onActivated: index => window.backend.selectEnvironment(index)
                Accessible.name: "Активное окружение"
            }
            ActionButton { colors: theme; text: "Окружения"; enabled: window.backend.storageReady; onClicked: environmentDialog.open() }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 22; color: theme.edge }
            ActionButton {
                colors: theme
                glyph: theme.dark ? "sun" : "moon"
                kind: "bordered"
                Layout.preferredWidth: 36
                Accessible.name: theme.dark ? "Светлая тема" : "Тёмная тема"
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: Accessible.name
                onClicked: theme.dark = !theme.dark
            }
        }
    }

    footer: Rectangle {
        color: theme.panel
        height: 32
        Rectangle { width: parent.width; height: 1; color: theme.edge }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 8
            Rectangle {
                Layout.preferredWidth: 6
                Layout.preferredHeight: 6
                radius: 3
                color: window.pageIndex === 1
                    ? (window.backend.socketState === "connected" ? theme.positive : theme.quiet)
                    : (window.backend.busy ? theme.accent : theme.positive)
                Behavior on color { ColorAnimation { duration: theme.motion } }
            }
            Label {
                text: window.backend.status
                textFormat: Text.PlainText
                color: theme.muted
                elide: Text.ElideRight
                Layout.fillWidth: true
                font.pixelSize: 11
            }
            Label {
                visible: window.pageIndex === 0
                color: theme.quiet
                font.pixelSize: 11
                text: "Ctrl+Enter  Отправить     Ctrl+S  Сохранить"
            }
        }
    }

    AnimatedStack {
        anchors.fill: parent
        anchors.margins: 12
        colors: theme
        currentIndex: window.pageIndex

        SplitView {
            orientation: Qt.Horizontal
            handle: Item {
                id: columnGrip
                implicitWidth: 10
                Rectangle {
                    anchors.centerIn: parent
                    width: 3
                    height: 25
                    radius: 1.5
                    color: columnGrip.SplitHandle.pressed ? theme.accent
                        : columnGrip.SplitHandle.hovered ? theme.edgeStrong : theme.edge
                    Behavior on color { ColorAnimation { duration: theme.fast } }
                }
            }

            Sidebar {
                id: sidebar
                backend: window.backend
                colors: theme
                SplitView.preferredWidth: 252
                SplitView.minimumWidth: 215
                SplitView.maximumWidth: 390
            }

            ColumnLayout {
                SplitView.fillWidth: true
                SplitView.minimumWidth: 650
                spacing: 7

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumHeight: 37
                    Layout.preferredHeight: 37
                    Layout.maximumHeight: 37
                    spacing: 7

                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: tabRow.width
                        contentHeight: height
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

                        Row {
                            id: tabRow
                            height: parent.height
                            spacing: 5
                            Repeater {
                                model: window.backend.tabs
                                delegate: Rectangle {
                                    id: tab
                                    required property int index
                                    required property var modelData
                                    readonly property bool active: index === window.backend.activeTab
                                    readonly property color methodInk: theme.methodColor(modelData.method)
                                    width: Math.min(224, Math.max(139, tabLabel.implicitWidth + 83))
                                    height: 34
                                    radius: 7
                                    color: active ? theme.panel : tabClick.containsMouse ? theme.hover : "transparent"
                                    border.color: active ? theme.edge : "transparent"
                                    Behavior on color { ColorAnimation { duration: theme.fast } }

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        height: 2
                                        radius: 1
                                        color: theme.accent
                                        opacity: tab.active ? 1 : 0
                                        Behavior on opacity { NumberAnimation { duration: theme.motion } }
                                    }
                                    MouseArea {
                                        id: tabClick
                                        anchors.fill: parent
                                        anchors.rightMargin: 30
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: window.backend.selectTab(tab.index)
                                    }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 2
                                        spacing: 6
                                        Label {
                                            text: tab.modelData.method
                                            color: tab.methodInk
                                            font.family: theme.monoFamily
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                        Label {
                                            id: tabLabel
                                            text: tab.modelData.label
                                            textFormat: Text.PlainText
                                            color: tab.active ? theme.text : theme.muted
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        ActionButton {
                                            colors: theme
                                            glyph: "close"
                                            glyphSize: 13
                                            Layout.preferredWidth: 26
                                            Layout.preferredHeight: 26
                                            onClicked: window.backend.closeTab(tab.index)
                                            Accessible.name: "Закрыть вкладку"
                                        }
                                    }
                                }
                            }
                            ActionButton {
                                colors: theme
                                glyph: "add"
                                width: 33
                                height: 34
                                onClicked: window.backend.addTab()
                                Accessible.name: "Новая вкладка"
                            }
                        }
                    }
                    ActionButton { colors: theme; glyph: "terminal"; text: "Импорт cURL"; onClicked: curlDialog.open() }
                    ActionButton {
                        colors: theme
                        kind: "bordered"
                        glyph: "save"
                        text: "Сохранить"
                        Accessible.name: "Сохранить запрос"
                        enabled: window.backend.storageReady
                        onClicked: window.backend.saveRequest()
                    }
                }

                SplitView {
                    id: requestAndResponse
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    orientation: Qt.Vertical
                    Connections {
                        target: window.backend
                        function onActiveTabChanged() { requestTabEnter.restart() }
                    }
                    NumberAnimation {
                        id: requestTabEnter
                        target: requestAndResponse
                        property: "opacity"
                        from: 0.76
                        to: 1
                        duration: theme.motion
                        easing.type: Easing.OutCubic
                    }
                    handle: Item {
                        id: rowGrip
                        implicitHeight: 10
                        Rectangle {
                            anchors.centerIn: parent
                            width: 27
                            height: 3
                            radius: 1.5
                            color: rowGrip.SplitHandle.pressed ? theme.accent
                                : rowGrip.SplitHandle.hovered ? theme.edgeStrong : theme.edge
                            Behavior on color { ColorAnimation { duration: theme.fast } }
                        }
                    }

                    RequestPane {
                        id: requestPane
                        backend: window.backend
                        colors: theme
                        SplitView.preferredHeight: 327
                        SplitView.minimumHeight: 254
                    }
                    ResponsePane {
                        backend: window.backend
                        colors: theme
                        SplitView.fillHeight: true
                        SplitView.minimumHeight: 175
                    }
                }
            }
        }

        Loader {
            active: window.socketLoaded
            sourceComponent: SocketPane { backend: window.backend; colors: theme }
        }
    }

    Shortcut { sequence: "Ctrl+T"; enabled: window.pageIndex === 0; onActivated: window.backend.addTab() }
    Shortcut { sequence: "Ctrl+W"; enabled: window.pageIndex === 0; onActivated: window.backend.closeTab(window.backend.activeTab) }
    Shortcut { sequence: "Ctrl+L"; enabled: window.pageIndex === 0; onActivated: requestPane.focusUrl() }
    Shortcut { sequence: "Ctrl+K"; enabled: window.pageIndex === 0; onActivated: sidebar.focusSearch() }
    Shortcut { sequence: "Ctrl+Return"; enabled: window.pageIndex === 0; onActivated: window.backend.sendRequest() }
    Shortcut { sequence: "Escape"; enabled: window.pageIndex === 0 && window.backend.busy; onActivated: window.backend.cancelRequest() }
    Shortcut {
        sequence: StandardKey.Save
        enabled: window.pageIndex === 0 && window.backend.storageReady
        onActivated: window.backend.saveRequest()
    }

    TraceDialog {
        colors: theme
        id: curlDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: "Импорт cURL"
        width: Math.min(620, window.width - 50)
        height: 260
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: { curlText.text = ""; curlText.forceActiveFocus() }
        onAccepted: window.backend.importCurlCommand(curlText.text)
        contentItem: ScrollView {
            EditorArea {
                colors: theme
                id: curlText
                placeholderText: "curl https://api.example.com/v1/items"
                wrapMode: TextEdit.Wrap
                selectByMouse: true

            }
        }
    }

    TraceDialog {
        colors: theme
        id: environmentDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: "Окружения"
        width: Math.min(550, window.width - 50)
        height: 350
        modal: true
        standardButtons: Dialog.Save | Dialog.Cancel
        onOpened: loadSelected(window.backend.environmentIndex)
        onAccepted: window.backend.saveEnvironment(environmentName.text, variables.text)

        function loadSelected(index) {
            envSelector.currentIndex = index
            environmentName.text = index > 0 ? window.backend.environmentNames[index] : ""
            variables.text = window.backend.environmentFields(environmentName.text)
        }

        contentItem: ColumnLayout {
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                TraceCombo {
                    colors: theme
                    id: envSelector
                    Layout.fillWidth: true
                    model: ["Новое окружение"].concat(window.backend.environmentNames.slice(1))
                    onActivated: index => environmentDialog.loadSelected(index)
                }
                ActionButton {
                    colors: theme
                    text: "Удалить…"
                    enabled: envSelector.currentIndex > 0
                    onClicked: deleteEnvironment.open()
                }
            }
            LineEdit {
                colors: theme
                id: environmentName
                Layout.fillWidth: true
                placeholderText: "Имя окружения"
                Accessible.name: "Имя окружения"
            }
            Label { text: "По одной паре имя=значение на строку. Префикс ! задаёт секрет."; color: theme.muted; Layout.fillWidth: true; wrapMode: Text.Wrap }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                EditorArea {
                colors: theme
                    id: variables

                    placeholderText: "base=https://api.example.com\n!token=значение"
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    Accessible.name: "Переменные окружения"
                }
            }
        }
    }

    TraceDialog {
        colors: theme
        id: deleteEnvironment
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: "Удалить окружение?"
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        contentItem: Label { text: environmentName.text; textFormat: Text.PlainText; color: theme.text }
        onAccepted: {
            window.backend.deleteEnvironment(window.backend.environmentNames[envSelector.currentIndex])
            environmentDialog.loadSelected(0)
        }
    }
}
