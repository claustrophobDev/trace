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

    function focusUrl() { url.forceActiveFocus(); url.selectAll() }

    component FieldEditor: ColumnLayout {
        id: fieldEditor
        required property string field
        required property string hint
        property string example: ""
        spacing: 6
        Label {
            Layout.fillWidth: true
            text: fieldEditor.hint
            color: root.colors.muted
            font.pixelSize: 11
            wrapMode: Text.Wrap
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            EditorArea {
                id: input
                colors: root.colors
                text: root.backend.draft[fieldEditor.field] ?? ""
                placeholderText: fieldEditor.example
                wrapMode: TextEdit.Wrap
                Accessible.name: fieldEditor.hint
                onTextChanged: {
                    if (activeFocus && text !== root.backend.draft[fieldEditor.field])
                        root.backend.setField(fieldEditor.field, text)
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 13
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Label { text: "Запрос"; color: root.colors.text; font.pixelSize: 16; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            LineEdit {
                colors: root.colors
                Layout.preferredWidth: 266
                Layout.preferredHeight: 30
                text: root.backend.draft.name ?? ""
                placeholderText: "Название запроса"
                maximumLength: 160
                Accessible.name: "Название запроса"
                onTextEdited: root.backend.setField("name", text)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 7
            TraceCombo {
                colors: root.colors
                ink: root.colors.methodColor(root.backend.draft.method)
                Layout.preferredWidth: 104
                Layout.preferredHeight: 39
                font.family: root.colors.monoFamily
                font.weight: Font.DemiBold
                model: ["GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"]
                currentIndex: Math.max(0, indexOfValue(root.backend.draft.method))
                onActivated: index => root.backend.setField("method", valueAt(index))
                Accessible.name: "Метод HTTP"
            }
            LineEdit {
                id: url
                colors: root.colors
                Layout.fillWidth: true
                Layout.preferredHeight: 39
                font.family: root.colors.monoFamily
                text: root.backend.draft.url ?? ""
                placeholderText: "https://api.example.com/v1/items"
                Accessible.name: "URL запроса"
                onTextEdited: root.backend.setField("url", text)
                onAccepted: root.backend.sendRequest()
            }
            ActionButton {
                colors: root.colors
                kind: root.backend.busy ? "bordered" : "primary"
                glyph: root.backend.busy ? "stop" : "send"
                Layout.preferredWidth: 127
                Layout.preferredHeight: 39
                text: root.backend.busy ? "Отменить" : "Отправить"
                onClicked: root.backend.busy ? root.backend.cancelRequest() : root.backend.sendRequest()
            }
        }

        SegmentStrip {
            id: editorTabs
            colors: root.colors
            Layout.fillWidth: true
            labels: ["Параметры", "Заголовки", "Cookies", "Тело", "Авторизация", "Проверки", "Опции"]
            onSelected: index => currentIndex = index
        }

        AnimatedStack {
            colors: root.colors
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: editorTabs.currentIndex

            FieldEditor { field: "query"; hint: "Имя=значение. Повторяющиеся параметры разрешены."; example: "limit=50\nformat=json" }
            FieldEditor { field: "headers"; hint: "Имя: значение. Префикс ! скрывает значение при сохранении."; example: "Accept: application/json\n!X-Private: значение" }
            FieldEditor { field: "cookies"; hint: "По одной паре имя=значение на строку."; example: "session=значение" }

            ColumnLayout {
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    TraceCombo {
                        id: bodyKind
                        colors: root.colors
                        Layout.preferredWidth: 220
                        model: ["Без тела", "JSON", "XML", "Текст", "form-data", "x-www-form-urlencoded", "Бинарный файл"]
                        currentIndex: root.backend.draft.bodyKind
                        Accessible.name: "Вид тела запроса"
                        onActivated: index => root.backend.setField("bodyKind", index)
                    }
                    CheckBox {
                        visible: bodyKind.currentIndex > 0 && bodyKind.currentIndex < 6
                        text: "Сохранять тело в коллекции"
                        checked: root.backend.draft.keepBody
                        onToggled: root.backend.setField("keepBody", checked)
                    }
                }
                FieldEditor {
                    field: "body"
                    visible: bodyKind.currentIndex > 0 && bodyKind.currentIndex < 6
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    hint: bodyKind.currentIndex === 4 ? "Имя=значение. Для файла укажите имя=@путь."
                        : bodyKind.currentIndex === 5 ? "По одной паре имя=значение на строку."
                        : "Текст запроса"
                    example: bodyKind.currentIndex === 1 ? '{ "name": "Example" }' : ""
                }
                RowLayout {
                    visible: bodyKind.currentIndex === 6
                    Layout.fillWidth: true
                    LineEdit {
                        colors: root.colors
                        Layout.fillWidth: true
                        text: root.backend.draft.bodyFile ?? ""
                        placeholderText: "Путь к бинарному файлу"
                        onTextEdited: root.backend.setField("bodyFile", text)
                    }
                    ActionButton { colors: root.colors; kind: "bordered"; glyph: "folder"; text: "Файл…"; onClicked: bodyPicker.open() }
                }
                Item { Layout.fillHeight: true; visible: bodyKind.currentIndex === 0 || bodyKind.currentIndex === 6 }
            }

            ColumnLayout {
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    TraceCombo {
                        id: auth
                        colors: root.colors
                        Layout.preferredWidth: 180
                        model: ["Без авторизации", "Basic Auth", "Bearer Token", "API Key"]
                        currentIndex: root.backend.draft.authKind
                        Accessible.name: "Вид авторизации"
                        onActivated: index => root.backend.setField("authKind", index)
                    }
                    LineEdit {
                        colors: root.colors
                        Layout.fillWidth: true
                        visible: auth.currentIndex === 1 || auth.currentIndex === 3
                        text: auth.currentIndex === 3 ? root.backend.draft.keyName : root.backend.draft.authUser
                        placeholderText: auth.currentIndex === 3 ? "Имя параметра" : "Имя пользователя"
                        onTextEdited: root.backend.setField(auth.currentIndex === 3 ? "keyName" : "authUser", text)
                    }
                    CheckBox {
                        visible: auth.currentIndex === 3
                        text: "В URL"
                        checked: root.backend.draft.keyInQuery
                        onToggled: root.backend.setField("keyInQuery", checked)
                    }
                }
                LineEdit {
                    colors: root.colors
                    Layout.fillWidth: true
                    visible: auth.currentIndex !== 0
                    echoMode: TextInput.Password
                    text: root.backend.draft.authSecret ?? ""
                    placeholderText: auth.currentIndex === 1 ? "Пароль или {{переменная}}" : "Ключ или {{переменная}}"
                    onTextEdited: root.backend.setField("authSecret", text)
                }
                Item { Layout.fillHeight: true }
            }

            FieldEditor {
                field: "checks"
                hint: "По одному правилу на строку. Для секретного правила добавьте !."
                example: "status = 200\nexists $.data.id\njson $.data.id = 42\ntime <= 800"
            }

            ColumnLayout {
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Таймаут, мс" }
                    SpinBox {
                        from: 1; to: 600000; stepSize: 1000; editable: true
                        value: root.backend.draft.timeout
                        onValueModified: root.backend.setField("timeout", value)
                    }
                    CheckBox {
                        text: "Перенаправления в пределах источника"
                        checked: root.backend.draft.redirects
                        onToggled: root.backend.setField("redirects", checked)
                    }
                    SpinBox {
                        from: 1; to: 30; editable: true; enabled: root.backend.draft.redirects
                        value: root.backend.draft.maxRedirects
                        onValueModified: root.backend.setField("maxRedirects", value)
                        Accessible.name: "Лимит перенаправлений"
                    }
                    Item { Layout.fillWidth: true }
                }
                CheckBox {
                    text: "Скрывать URL при сохранении и экспорте"
                    checked: root.backend.draft.privateUrl
                    onToggled: root.backend.setField("privateUrl", checked)
                }
                Label { text: "HTTPS всегда проверяет сертификат сервера."; color: root.colors.muted; font.pixelSize: 11 }
                Item { Layout.fillHeight: true }
            }
        }
    }

    Native.FileDialog {
        id: bodyPicker
        title: "Выберите файл для запроса"
        onAccepted: root.backend.chooseBodyFile(selectedFile)
    }
}
