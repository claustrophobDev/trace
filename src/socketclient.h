#pragma once

#include <QObject>

class QWebSocket;

namespace trace {

class SocketClient final : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    void open(const QString &endpoint);
    void close();
    void send(const QString &message);

signals:
    void state(const QString &state);
    void event(const QString &kind, const QString &text);

private:
    QWebSocket *createSocket();
    QWebSocket *socket_ = nullptr;
};

} // namespace trace
