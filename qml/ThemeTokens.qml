import QtQuick

Item {
    property bool dark: true
    readonly property bool changingTheme: themeSwitch.running
    onDarkChanged: themeSwitch.restart()

    readonly property int motion: 155
    readonly property int fast: 110
    readonly property string monoFamily: Qt.platform.os === "windows" ? "Consolas" : "Monospace"

    property color window: dark ? "#111016" : "#eeedf4"
    property color panel: dark ? "#1a1922" : "#fcfbfe"
    property color surface: dark ? "#231f2d" : "#f2eff8"
    property color editor: dark ? "#13121a" : "#f8f7fc"
    property color edge: dark ? "#34313f" : "#dcd7e8"
    readonly property color edgeStrong: dark ? "#484358" : "#c7bfd9"
    readonly property color hover: dark ? "#2c2839" : "#eae4f6"
    readonly property color selected: dark ? "#312747" : "#e7dcfb"
    property color text: dark ? "#f1edf8" : "#292238"
    property color muted: dark ? "#b2aabe" : "#645b76"
    readonly property color quiet: dark ? "#948ba4" : "#726781"
    property color accent: dark ? "#cbb5ff" : "#663bab"
    readonly property color action: dark ? "#c6afff" : "#6944b7"
    readonly property color actionHover: dark ? "#d3c0ff" : "#7550c3"
    readonly property color actionText: dark ? "#25183b" : "#ffffff"
    readonly property color positive: dark ? "#8bdfb6" : "#216b50"
    readonly property color negative: dark ? "#ffa6b7" : "#9b304f"
    readonly property color warm: dark ? "#efc28d" : "#82501e"
    readonly property color info: dark ? "#a9c5fd" : "#365e9b"

    Timer { id: themeSwitch; interval: 180 }

    function methodColor(method) {
        if (method === "GET" || method === "HEAD")
            return positive
        if (method === "POST")
            return warm
        if (method === "DELETE")
            return negative
        if (method === "PUT" || method === "PATCH")
            return info
        return accent
    }

    Behavior on window { ColorAnimation { duration: 170 } }
    Behavior on panel { ColorAnimation { duration: 170 } }
    Behavior on surface { ColorAnimation { duration: 170 } }
    Behavior on editor { ColorAnimation { duration: 170 } }
    Behavior on edge { ColorAnimation { duration: 170 } }
    Behavior on text { ColorAnimation { duration: 170 } }
    Behavior on muted { ColorAnimation { duration: 170 } }
    Behavior on accent { ColorAnimation { duration: 170 } }
}
