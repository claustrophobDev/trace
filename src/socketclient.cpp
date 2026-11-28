#include "socketclient.h"
#include "request.h"

#include <QTimer>
#include <QWebSocket>

namespace trace {

QWebSocket *SocketClient::createSocket()
{
    auto *socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    socket->setMaxAllowedIncomingMessageSize(2 * 1024 * 1024);
    connect(socket, &QWebSocket::connected, this, [this] {
        emit state("connected");
        emit event("open", QStringLiteral("Соединение установлено."));
    });
    connect(socket, &QWebSocket::disconnected, this, [this] {
        emit state("idle");
        emit event("close", QStringLiteral("Соединение закрыто."));
    });
    connect(socket, &QWebSocket::errorOccurred, this, [this, socket](QAbstractSocket::SocketError error) {
        if (socket->state() == QAbstractSocket::UnconnectedState)
            emit state("idle");
        emit event("error", error == QAbstractSocket::SslHandshakeFailedError
            ? QStringLiteral("Не удалось проверить TLS.")
            : QStringLiteral("Ошибка WebSocket (%1).").arg(int(error)));
    });
    connect(socket, &QWebSocket::textMessageReceived, this, [this](const QString &message) {
        emit event("in", message.size() > 4096 ? message.left(4096) + QStringLiteral("…") : message);
    });
    connect(socket, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray &message) {
        emit event("in", QStringLiteral("Двоичное сообщение, %1 байт\n%2").arg(message.size())
            .arg(QString::fromLatin1(message.first(qMin(qsizetype(256), message.size())).toHex(' '))));
    });
    return socket;
}

void SocketClient::open(const QString &endpoint)
{
    const QUrl url(endpoint.trimmed());
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment() ||
        (url.scheme() != "ws" && url.scheme() != "wss")) {
        emit event("error", QStringLiteral("Укажите URL WebSocket с протоколом ws или wss."));
        return;
    }
    if (socket_) {
        if (socket_->state() != QAbstractSocket::UnconnectedState)
            return;
        socket_->deleteLater();
    }
    auto *socket = createSocket();
    socket_ = socket;
    emit state("connecting");
    emit event("connect", originLabel(url));
    socket->open(url);
    QTimer::singleShot(15000, socket, [this, socket] {
        if (socket_ == socket && socket->state() == QAbstractSocket::ConnectingState) {
            emit event("error", QStringLiteral("Время ожидания подключения истекло."));
            socket->abort();
            emit state("idle");
        }
    });
}

void SocketClient::close()
{
    if (!socket_)
        return;
    if (socket_->state() == QAbstractSocket::ConnectingState) {
        socket_->abort();
        emit state("idle");
    } else {
        socket_->close();
    }
}

void SocketClient::send(const QString &message)
{
    if (!socket_ || socket_->state() != QAbstractSocket::ConnectedState)
        return;
    if (message.toUtf8().size() > 2 * 1024 * 1024) {
        emit event("error", QStringLiteral("Сообщение превышает 2 МиБ."));
        return;
    }
    if (socket_->sendTextMessage(message) < 0) {
        emit event("error", QStringLiteral("Сообщение не отправлено."));
        return;
    }
    emit event("out", message.size() > 4096 ? message.left(4096) + QStringLiteral("…") : message);
}

} // namespace trace
