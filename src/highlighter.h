#pragma once

#include <QPointer>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QtQml/qqmlregistration.h>

namespace trace {

class ResponseHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickTextDocument *target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY kindChanged)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)

public:
    explicit ResponseHighlighter(QObject *parent = nullptr) : QSyntaxHighlighter(parent) {}
    QQuickTextDocument *target() const { return target_; }
    QString kind() const { return kind_; }
    bool dark() const { return dark_; }
    void setTarget(QQuickTextDocument *target);
    void setKind(const QString &kind);
    void setDark(bool dark);

signals:
    void targetChanged();
    void kindChanged();
    void darkChanged();

protected:
    void highlightBlock(const QString &text) override;

private:
    QPointer<QQuickTextDocument> target_;
    QString kind_;
    bool dark_ = true;
};

} // namespace trace
