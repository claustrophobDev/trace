#include "highlighter.h"

#include <QColor>
#include <QRegularExpression>

namespace trace {

void ResponseHighlighter::setTarget(QQuickTextDocument *target)
{
    if (target_ == target)
        return;
    target_ = target;
    setDocument(target ? target->textDocument() : nullptr);
    emit targetChanged();
}

void ResponseHighlighter::setKind(const QString &kind)
{
    if (kind_ == kind)
        return;
    kind_ = kind;
    rehighlight();
    emit kindChanged();
}

void ResponseHighlighter::setDark(bool dark)
{
    if (dark_ == dark)
        return;
    dark_ = dark;
    rehighlight();
    emit darkChanged();
}

void ResponseHighlighter::highlightBlock(const QString &text)
{
    static const QRegularExpression jsonTokens(QStringLiteral(
        R"re(("(?:[^"\\]|\\.)*")(\s*:)?|(-?\b\d+(?:\.\d+)?(?:[eE][+-]?\d+)?\b)|\b(true|false|null)\b)re"));
    static const QRegularExpression xmlTokens(QStringLiteral(
        R"re((</?[\w:.-]+|/?>|<\?[\w:-]+|\?>)|("[^"]*"|'[^']*')|([\w:.-]+)(?=\s*=))re"));
    if (kind_ != "json" && kind_ != "xml")
        return;

    const QColor stringColor(dark_ ? "#9bdec2" : "#246345");
    const QColor keyColor(dark_ ? "#cbb5ff" : "#6941ae");
    const QColor scalarColor(dark_ ? "#edbf8b" : "#874f24");
    // Длинные строки ответа видны целиком в рамках предпросмотра, но не требуют полной подсветки.
    const auto snippet = QStringView(text).left(qMin(qsizetype(8192), text.size()));
    auto matches = (kind_ == "json" ? jsonTokens : xmlTokens).globalMatchView(snippet);
    while (matches.hasNext()) {
        const auto match = matches.next();
        auto color = scalarColor;
        int group = 0;
        if (kind_ == "json" && match.hasCaptured(1)) {
            group = 1;
            color = match.hasCaptured(2) ? keyColor : stringColor;
        } else if (kind_ == "xml") {
            color = match.hasCaptured(2) ? stringColor : keyColor;
        }
        QTextCharFormat format;
        format.setForeground(color);
        setFormat(int(match.capturedStart(group)), int(match.capturedLength(group)), format);
    }
}

} // namespace trace
