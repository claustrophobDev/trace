#include "httpclient.h"
#include "request.h"
#include "socketclient.h"
#include "store.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QScopedPointer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketServer>

#include <memory>

using namespace trace;

namespace {

constexpr qint64 largeSize = 16 * 1024 * 1024;

class Loopback : public QTcpServer
{
public:
    Loopback()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket, input = QByteArray(), answered = false]() mutable {
                    input += socket->readAll();
                    const auto headerEnd = input.indexOf("\r\n\r\n");
                    if (answered || headerEnd < 0)
                        return;
                    qint64 contentLength = 0;
                    for (const auto &line : input.first(headerEnd).split('\n'))
                        if (line.toLower().startsWith("content-length:"))
                            contentLength = line.mid(15).trimmed().toLongLong();
                    if (input.size() < headerEnd + 4 + contentLength)
                        return;
                    answered = true;
                    lastRequest = input;
                    const auto firstLine = input.first(input.indexOf("\r\n")).split(' ');
                    reply(socket, firstLine.value(0), firstLine.value(1), input.mid(headerEnd + 4));
                });
            }
        });
    }

    QString url(const QString &path) const
    {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path);
    }
    QByteArray lastRequest;

private:
    void reply(QTcpSocket *socket, const QByteArray &method, const QByteArray &path, const QByteArray &body)
    {
        if (path == "/wait")
            return;
        if (path == "/big") {
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nConnection: close\r\n"
                          "Content-Length: " + QByteArray::number(largeSize) + "\r\n\r\n");
            auto left = std::make_shared<qint64>(largeSize);
            const auto push = [socket, left] {
                while (*left > 0 && socket->bytesToWrite() < 128 * 1024) {
                    const auto size = qMin(qint64(64 * 1024), *left);
                    if (socket->write(QByteArray(size, 'x')) != size) {
                        socket->abort();
                        return;
                    }
                    *left -= size;
                }
                if (*left == 0 && socket->state() == QAbstractSocket::ConnectedState)
                    socket->disconnectFromHost();
            };
            connect(socket, &QTcpSocket::bytesWritten, socket, [push](qint64) { push(); });
            push();
            return;
        }
        QByteArray status = "200 OK";
        QByteArray payload = path == "/echo" ? body : QByteArray(R"({"field":[{"id":42}]})");
        QByteArray extra;
        if (path == "/missing")
            status = "404 Not Found";
        if (path == "/next" || path == "/outside") {
            status = "302 Found";
            payload.clear();
            extra = path == "/next" ? "Location: /ok\r\n" : "Location: http://127.0.0.1:1/outside\r\n";
        }
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nConnection: close\r\n"
                      "Content-Length: " + QByteArray::number(payload.size()) + "\r\n" + extra + "\r\n");
        if (method != "HEAD")
            socket->write(payload);
        socket->disconnectFromHost();
    }
};

QVariantMap result(const QSignalSpy &spy) { return spy.last().at(1).toMap(); }
QVariantMap at(const QVariantList &rows, qsizetype index) { return rows.at(index).toMap(); }

} // namespace

class TraceTests final : public QObject
{
    Q_OBJECT
private slots:
    void prepareRequestKeepsQueryAndEncodesForm();
    void authorization_data();
    void authorization();
    void rejectsInvalidRequest();
    void importsCurlWithoutRunningIt();
    void checksStatusJsonAndTime();
    void storageAndExportPreserveOnlyAllowedValues();
    void publicDraftRemovesLocalAttachmentPaths();
    void sendsRequestsAndChecksRedirects();
    void sendsFormsAndFiles();
    void cancelsAndTimesOut();
    void streamsLargeResponse();
    void webSocketEcho();
};

void TraceTests::prepareRequestKeepsQueryAndEncodesForm()
{
    QVariantMap draft{{"url", "{{base}}/items?x=1#anchor"}, {"method", "POST"}, {"query", "q=a&b\nq=plus+"},
        {"headers", "Accept: application/json"}, {"cookies", "locale=ru"}, {"timeout", 1350},
        {"bodyKind", int(BodyKind::Form)}, {"body", "name=a b+c"}};
    QString error;
    const auto request = prepareRequest(draft, "base=https://example.test", error);

    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(request.request.url().toEncoded(), QByteArray("https://example.test/items?x=1&q=a%26b&q=plus%2B"));
    QCOMPARE(request.request.rawHeader("Cookie"), QByteArray("locale=ru"));
    QCOMPARE(request.body, QByteArray("name=a+b%2Bc"));
    QCOMPARE(request.timeoutMs, 1350);
    QCOMPARE(request.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(), int(QNetworkRequest::SameOriginRedirectPolicy));
    QVERIFY(request.request.sslConfiguration().peerVerifyMode() != QSslSocket::VerifyNone);
}

void TraceTests::authorization_data()
{
    QTest::addColumn<int>("kind");
    QTest::addColumn<bool>("query");
    QTest::addColumn<QByteArray>("header");
    QTest::addColumn<QByteArray>("expected");
    QTest::newRow("basic") << int(AuthKind::Basic) << false << QByteArray("Authorization") << QByteArray("Basic dXNlcjpwdw==");
    QTest::newRow("bearer") << int(AuthKind::Bearer) << false << QByteArray("Authorization") << QByteArray("Bearer pw");
    QTest::newRow("api header") << int(AuthKind::ApiKey) << false << QByteArray("X-API-Key") << QByteArray("pw");
    QTest::newRow("api query") << int(AuthKind::ApiKey) << true << QByteArray() << QByteArray("X-API-Key=pw");
}

void TraceTests::authorization()
{
    QFETCH(int, kind);
    QFETCH(bool, query);
    QFETCH(QByteArray, header);
    QFETCH(QByteArray, expected);
    QString error;
    const auto request = prepareRequest({{"url", "https://example.test"}, {"authKind", kind},
        {"authUser", "user"}, {"authSecret", "{{vault}}"}, {"keyInQuery", query}}, "!vault=pw", error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(query ? request.request.url().query().toLatin1() : request.request.rawHeader(header), expected);
}

void TraceTests::rejectsInvalidRequest()
{
    QString error;
    prepareRequest({{"url", "https://example.test"}, {"headers", "Content-Length: 1"}}, {}, error);
    QVERIFY(!error.isEmpty());

    prepareRequest({{"url", "{{missing}}/v1"}}, {}, error);
    QVERIFY(error.contains("missing"));
    prepareRequest({{"url", "file:///tmp/local"}}, {}, error);
    QVERIFY(!error.isEmpty());
    prepareRequest({{"url", "https://account:password@example.test"}}, {}, error);
    QVERIFY(!error.isEmpty());
}

void TraceTests::importsCurlWithoutRunningIt()
{
    const auto imported = importCurl(QString::fromLatin1(
        R"(curl 'https://example.test/a' -X PATCH -H 'X-Test: a b' --json '{"name":"demo"}' -u 'user:pw' -L -m 2.5)"));
    QVERIFY2(imported.error.isEmpty(), qPrintable(imported.error));
    QCOMPARE(imported.draft.value("method").toString(), QString("PATCH"));
    QCOMPARE(imported.draft.value("body").toString(), QString(R"({"name":"demo"})"));
    QCOMPARE(imported.draft.value("headers").toString(), QString("X-Test: a b"));
    QCOMPARE(imported.draft.value("authSecret").toString(), QString("pw"));
    QCOMPARE(imported.draft.value("timeout").toInt(), 2500);
    QVERIFY(imported.draft.value("redirects").toBool());
    QVERIFY(!importCurl("curl --insecure https://example.test").error.isEmpty());
    QVERIFY(!importCurl("curl 'https://example.test").error.isEmpty());
}

void TraceTests::checksStatusJsonAndTime()
{
    const auto checks = checkResponse("status = 200\nexists $.items[0].id\njson $.items.0.id = 42\n"
                                        "exists $.flag\ntime <= 20\njson $.missing = null", 200, 21,
                                        R"({"items":[{"id":42}],"flag":null})");
    QCOMPARE(checks.size(), 6);
    for (int i = 0; i < 4; ++i)
        QVERIFY(at(checks, i).value("passed").toBool());
    QVERIFY(!at(checks, 4).value("passed").toBool());
    QVERIFY(!at(checks, 5).value("passed").toBool());
}

void TraceTests::storageAndExportPreserveOnlyAllowedValues()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath("workspace.db");
    Store store;
    QSignalSpy opened(&store, &Store::loaded);
    store.open(path);
    QCOMPARE(opened.count(), 1);

    const QVariantMap draft{{"url", "https://someone:pw@example.test/items?access_token=hidden-url&limit=10"},
        {"headers", "Accept: application/json\n!X-Local: hidden-header\nAuthorization: Bearer {{token}}"},
        {"authSecret", "hidden-auth"}, {"cookies", "pref=hidden-cookie"}, {"body", "hidden-body"}};
    const QVariantList nodes{
        QVariantMap{{"id", "collection"}, {"parent", QString("")}, {"folder", true}, {"name", "Collection"}},
        QVariantMap{{"id", "folder"}, {"parent", "collection"}, {"folder", true}, {"name", "Folder"}},
        QVariantMap{{"id", "request"}, {"parent", "folder"}, {"folder", false}, {"name", "Request"}, {"request", draft}}
    };
    store.saveNodes(nodes);
    store.saveEnvironment("local", "base=https://example.test\n!token=hidden-env");
    store.addHistory("GET", "https://example.test/private/path?header=hidden-history", {}, 200, 30);

    const auto safePath = directory.filePath("safe.json");
    const auto fullPath = directory.filePath("full.json");
    store.exportCollection(safePath, nodes, false);
    store.exportCollection(fullPath, nodes, true);
    QFile safe(safePath), full(fullPath);
    QVERIFY(safe.open(QIODevice::ReadOnly) && full.open(QIODevice::ReadOnly));
    const auto publicFile = safe.readAll();
    QVERIFY(!publicFile.contains("hidden-"));
    QVERIFY(publicFile.contains("{{token}}") && publicFile.contains("limit=10"));
    QVERIFY(full.readAll().contains("hidden-auth"));
    safe.close();
    full.close();

    QSignalSpy imported(&store, &Store::imported);
    store.importCollection(fullPath);
    QCOMPARE(imported.count(), 1);
    const auto importedRows = imported.first().first().toList();
    QCOMPARE(importedRows.size(), 3);
    QCOMPARE(at(importedRows, 2).value("request").toMap().value("authSecret").toString(), QString("hidden-auth"));
    QVERIFY(at(importedRows, 0).value("id").toString() != "collection");
    QCOMPARE(at(importedRows, 2).value("parent"), at(importedRows, 1).value("id"));

    Store reopened;
    QSignalSpy saved(&reopened, &Store::loaded);
    reopened.open(path);
    QCOMPARE(saved.count(), 1);
    const auto snapshot = saved.first();
    QCOMPARE(snapshot.at(0).toList().size(), 6);
    QVERIFY(!QJsonDocument::fromVariant(snapshot.at(0)).toJson().contains("hidden-"));
    QCOMPARE(at(snapshot.at(1).toList(), 0).value("fields").toString(), QString("base=https://example.test"));
    QCOMPARE(at(snapshot.at(2).toList(), 0).value("origin").toString(), QString("https://example.test"));
}

void TraceTests::sendsRequestsAndChecksRedirects()
{
    Loopback server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    HttpClient client;
    QSignalSpy completed(&client, &HttpClient::completed);
    client.send(1, {{"url", server.url("/echo")}, {"method", "PATCH"}, {"bodyKind", int(BodyKind::Json)},
        {"body", R"({"id":51})"}, {"checks", "json $.id = 51"}}, {});
    QTRY_COMPARE(completed.count(), 1);
    QCOMPARE(result(completed).value("status").toInt(), 200);
    QVERIFY(at(result(completed).value("checks").toList(), 0).value("passed").toBool());
    QVERIFY(server.lastRequest.startsWith("PATCH /echo "));

    client.send(2, {{"url", server.url("/next")}, {"redirects", false}}, {});
    QTRY_COMPARE(completed.count(), 2);
    QCOMPARE(result(completed).value("status").toInt(), 302);

    client.send(3, {{"url", server.url("/next")}}, {});
    QTRY_COMPARE(completed.count(), 3);
    QCOMPARE(result(completed).value("status").toInt(), 200);

    client.send(4, {{"url", server.url("/outside")}}, {});
    QTRY_COMPARE(completed.count(), 4);
    QVERIFY(!result(completed).value("error").toString().isEmpty());

    client.send(5, {{"url", server.url("/missing")}}, {});
    QTRY_COMPARE(completed.count(), 5);
    QCOMPARE(result(completed).value("status").toInt(), 404);
    QVERIFY(result(completed).value("canSave").toBool());
}

void TraceTests::publicDraftRemovesLocalAttachmentPaths()
{
    const auto draft = publicDraft({{"bodyKind", int(BodyKind::Multipart)}, {"keepBody", true},
        {"body", "name=demo\nfile=@C:/private/file.txt\nportable=@{{file}}"}, {"bodyFile", "C:/private/file.bin"}});
    QCOMPARE(draft.value("body").toString(), QString("name=demo\nportable=@{{file}}"));
    QVERIFY(draft.value("bodyFile").toString().isEmpty());
}

void TraceTests::cancelsAndTimesOut()
{
    Loopback server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    HttpClient client;
    QSignalSpy completed(&client, &HttpClient::completed);
    client.send(1, {{"url", server.url("/wait")}, {"timeout", 40}}, {});
    QTRY_COMPARE(completed.count(), 1);
    QVERIFY(result(completed).value("error").toString().contains(QStringLiteral("истекло")));
    QVERIFY(!result(completed).value("canSave").toBool());

    client.send(2, {{"url", server.url("/wait")}}, {});
    client.cancel(2);
    QTRY_COMPARE(completed.count(), 2);
    QVERIFY(result(completed).value("error").toString().contains(QStringLiteral("отменён")));
}

void TraceTests::sendsFormsAndFiles()
{
    Loopback server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile file(directory.filePath("sample.bin"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    const auto binary = QByteArray::fromHex("007f80ff");
    QCOMPARE(file.write(binary), binary.size());
    file.close();

    HttpClient client;
    QSignalSpy completed(&client, &HttpClient::completed);
    const auto endpoint = server.url("/echo");
    client.send(1, {{"url", endpoint}, {"method", "PUT"}, {"bodyKind", int(BodyKind::Form)}, {"body", "q=a b"}}, {});
    QTRY_COMPARE(completed.count(), 1);
    QCOMPARE(result(completed).value("status").toInt(), 200);
    QVERIFY(server.lastRequest.startsWith("PUT /echo "));
    QVERIFY(server.lastRequest.endsWith("q=a+b"));

    client.send(2, {{"url", endpoint}, {"method", "POST"}, {"bodyKind", int(BodyKind::Multipart)},
        {"body", QString("name=sample\nfile=@") + file.fileName()}}, {});
    QTRY_COMPARE(completed.count(), 2);
    QCOMPARE(result(completed).value("status").toInt(), 200);
    QVERIFY(server.lastRequest.contains("multipart/form-data; boundary="));
    QVERIFY(server.lastRequest.contains("filename=\"sample.bin\""));
    QVERIFY(server.lastRequest.contains(binary));

    client.send(3, {{"url", endpoint}, {"method", "POST"}, {"bodyKind", int(BodyKind::Binary)},
        {"bodyFile", file.fileName()}}, {});
    QTRY_COMPARE(completed.count(), 3);
    QCOMPARE(result(completed).value("status").toInt(), 200);
    QVERIFY(server.lastRequest.endsWith(binary));

    for (const auto &method : QStringList{"DELETE", "HEAD", "OPTIONS"}) {
        const auto count = completed.count();
        client.send(quint64(count + 1), {{"url", endpoint}, {"method", method}}, {});
        QTRY_COMPARE(completed.count(), count + 1);
        QCOMPARE(result(completed).value("status").toInt(), 200);
        QVERIFY(server.lastRequest.startsWith(method.toLatin1() + " /echo "));
    }
}

void TraceTests::streamsLargeResponse()
{
    Loopback server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QThread worker;
    auto *client = new HttpClient;
    client->moveToThread(&worker);
    connect(&worker, &QThread::finished, client, &QObject::deleteLater);
    worker.start();
    const auto cleanup = qScopeGuard([&worker] { worker.quit(); worker.wait(); });

    QSignalSpy completed(client, &HttpClient::completed);
    const auto url = server.url("/big");
    QMetaObject::invokeMethod(client, [client, url] { client->send(9, {{"url", url}}, {}); }, Qt::QueuedConnection);
    QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 10000);

    const auto response = result(completed);
    QCOMPARE(response.value("bytes").toLongLong(), largeSize);
    QVERIFY(response.value("truncated").toBool());
    QVERIFY(response.value("body").toString().size() < 4096);

    const auto path = directory.filePath("response.bin");
    QSignalSpy saved(client, &HttpClient::fileSaved);
    QMetaObject::invokeMethod(client, [client, path] { client->save(9, path); }, Qt::QueuedConnection);
    QTRY_COMPARE(saved.count(), 1);
    QVERIFY(saved.first().first().toString().isEmpty());
    QCOMPARE(QFileInfo(path).size(), largeSize);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.read(4), QByteArray("xxxx"));
    QVERIFY(file.seek(largeSize - 4));
    QCOMPARE(file.read(4), QByteArray("xxxx"));
}

void TraceTests::webSocketEcho()
{
    QWebSocketServer server("Trace Test", QWebSocketServer::NonSecureMode);
    QVERIFY(server.listen(QHostAddress::LocalHost));
    connect(&server, &QWebSocketServer::newConnection, &server, [&] {
        auto *peer = server.nextPendingConnection();
        connect(peer, &QWebSocket::disconnected, peer, &QObject::deleteLater);
        connect(peer, &QWebSocket::textMessageReceived, peer, [peer](const QString &message) { peer->sendTextMessage(message); });
    });

    SocketClient socket;
    QSignalSpy states(&socket, &SocketClient::state);
    QSignalSpy messages(&socket, &SocketClient::event);
    socket.open(QStringLiteral("ws://127.0.0.1:%1/echo").arg(server.serverPort()));
    QTRY_VERIFY(!states.isEmpty() && states.last().first().toString() == "connected");
    socket.send(QStringLiteral("проверка"));
    QTRY_VERIFY(!messages.isEmpty() && messages.last().first().toString() == "in");
    QCOMPARE(messages.last().at(1).toString(), QStringLiteral("проверка"));
    socket.close();
    QTRY_VERIFY(states.last().first().toString() == "idle");
}

QTEST_GUILESS_MAIN(TraceTests)
#include "trace_tests.moc"
