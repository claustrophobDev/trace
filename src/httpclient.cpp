#include "httpclient.h"
#include "request.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QTimer>

namespace trace {
namespace {

constexpr qsizetype previewLimit = 64 * 1024;
constexpr qint64 checkLimit = 8 * 1024 * 1024;

QString networkError(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::NoError: return {};
    case QNetworkReply::HostNotFoundError: return QStringLiteral("Хост не найден.");
    case QNetworkReply::ConnectionRefusedError: return QStringLiteral("Сервер отклонил подключение.");
    case QNetworkReply::RemoteHostClosedError: return QStringLiteral("Сервер закрыл соединение.");
    case QNetworkReply::TimeoutError: return QStringLiteral("Время ожидания истекло.");
    case QNetworkReply::SslHandshakeFailedError: return QStringLiteral("Не удалось проверить TLS или выполнить рукопожатие.");
    case QNetworkReply::TooManyRedirectsError: return QStringLiteral("Превышено число перенаправлений.");
    case QNetworkReply::InsecureRedirectError: return QStringLiteral("Перенаправление заблокировано.");
    case QNetworkReply::OperationCanceledError: return QStringLiteral("Запрос отменён.");
    default: return QStringLiteral("Ошибка сети (%1).").arg(int(error));
    }
}

QByteArray multipartName(QString value)
{
    value.remove('\r').remove('\n').remove(QChar::Null);
    value.replace("\\", "\\\\").replace("\"", "\\\"");
    return value.toUtf8();
}

QString previewText(const QByteArray &bytes, const QByteArray &contentType, bool complete, QString &format)
{
    const auto prefix = bytes.first(qMin(qsizetype(100), bytes.size())).trimmed();
    if (contentType.contains("json") || (contentType.isEmpty() && (prefix.startsWith('{') || prefix.startsWith('['))))
        format = "json";
    else if (contentType.contains("xml") || prefix.startsWith("<?xml"))
        format = "xml";
    else
        format = "text";

    if ((contentType.startsWith("image/") || contentType.startsWith("audio/") || contentType.startsWith("video/")
        || contentType.contains("octet-stream") || bytes.contains('\0')) && format == "text") {
        format = "hex";
        QStringList lines;
        for (qsizetype offset = 0; offset < qMin(qsizetype(512), bytes.size()); offset += 16)
            lines.append(QStringLiteral("%1   %2").arg(offset, 6, 16, QLatin1Char('0'))
                         .arg(QString::fromLatin1(bytes.mid(offset, 16).toHex(' '))));
        return lines.join('\n');
    }

    QByteArray display = bytes;
    if (format == "json" && complete) {
        const auto document = QJsonDocument::fromJson(bytes);
        if (!document.isNull()) {
            const auto pretty = document.toJson(QJsonDocument::Indented);
            if (pretty.size() <= previewLimit)
                display = pretty;
        }
    }
    return QString::fromUtf8(display);
}

} // namespace

struct HttpClient::Job : QObject {
    explicit Job(quint64 token, QObject *parent) : QObject(parent), id(token)
    {
        body = new QTemporaryFile(QDir::temp().filePath("trace-response-XXXXXX"), this);
    }

    quint64 id;
    QNetworkReply *reply = nullptr;
    QTemporaryFile *body = nullptr;
    QTimer deadline;
    QElapsedTimer clock;
    QByteArray preview;
    QString checks;
    QString reason;
    QString origin;
    qint64 bytes = 0;
    qint64 progressAt = 0;
    bool discard = false;
};

void HttpClient::send(quint64 id, const QVariantMap &draft, const QString &environment)
{
    QString error;
    auto input = prepareRequest(draft, environment, error);
    if (!error.isEmpty()) {
        emit completed(id, {{"error", error}});
        return;
    }
    if (!manager_)
        manager_ = new QNetworkAccessManager(this);

    auto *job = new Job(id, this);
    job->checks = input.checks;
    job->origin = originLabel(input.request.url());
    if (!job->body->open()) {
        delete job;
        emit completed(id, {{"error", QStringLiteral("Не удалось создать файл для ответа.")}});
        return;
    }

    job->clock.start();
    if (input.multipart) {
        auto *body = new QHttpMultiPart(QHttpMultiPart::FormDataType, job);
        QMimeDatabase mime;
        for (const auto &source : input.parts) {
            QHttpPart part;
            auto disposition = QByteArray("form-data; name=\"") + multipartName(source.name) + '"';
            if (!source.file.isEmpty()) {
                auto *file = new QFile(source.file, body);
                if (!file->open(QIODevice::ReadOnly)) {
                    delete job;
                    emit completed(id, {{"error", QStringLiteral("Не удалось открыть файл form-data.")}});
                    return;
                }
                disposition += "; filename=\"" + multipartName(QFileInfo(source.file).fileName()) + '"';
                part.setHeader(QNetworkRequest::ContentTypeHeader, mime.mimeTypeForFile(source.file).name());
                part.setBodyDevice(file);
            } else {
                part.setBody(source.value.toUtf8());
            }
            part.setRawHeader("Content-Disposition", disposition);
            body->append(part);
        }
        input.request.setRawHeader("Content-Type", "multipart/form-data; boundary=" + body->boundary());
        job->reply = manager_->sendCustomRequest(input.request, input.method, body);
        body->setParent(job->reply);
    } else if (!input.file.isEmpty()) {
        auto *file = new QFile(input.file, job);
        if (!file->open(QIODevice::ReadOnly)) {
            delete job;
            emit completed(id, {{"error", QStringLiteral("Не удалось открыть бинарный файл.")}});
            return;
        }
        job->reply = manager_->sendCustomRequest(input.request, input.method, file);
        file->setParent(job->reply);
    } else {
        job->reply = manager_->sendCustomRequest(input.request, input.method, input.body);
    }

    jobs_.insert(id, job);
    job->reply->setReadBufferSize(256 * 1024);
    job->deadline.setSingleShot(true);
    connect(&job->deadline, &QTimer::timeout, job, [this, job] {
        stop(*job, QStringLiteral("Время ожидания истекло."));
    });
    connect(job->reply, &QIODevice::readyRead, job, [this, job] {
        if (!readBody(*job))
            stop(*job, QStringLiteral("Не удалось записать ответ на диск."));
    });
    connect(job->reply, &QNetworkReply::finished, job, [this, job] { finish(job); });
    job->deadline.start(input.timeoutMs);
}

bool HttpClient::readBody(Job &job)
{
    while (job.reply->bytesAvailable() > 0) {
        const auto data = job.reply->read(64 * 1024);
        if (data.isEmpty())
            break;
        if (job.body->write(data) != data.size())
            return false;
        job.bytes += data.size();
        if (job.preview.size() < previewLimit)
            job.preview += data.first(qMin(data.size(), previewLimit - job.preview.size()));
        if (job.clock.elapsed() - job.progressAt >= 100) {
            job.progressAt = job.clock.elapsed();
            emit downloaded(job.id, job.bytes);
        }
    }
    return true;
}

void HttpClient::finish(Job *job)
{
    job->deadline.stop();
    jobs_.remove(job->id);
    auto *reply = job->reply;
    if (job->reason.isEmpty() && (!readBody(*job) || !job->body->flush()))
        job->reason = QStringLiteral("Не удалось записать ответ на диск.");

    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const int code = int(reply->error());
    const bool httpStatusError = status >= 400 && code >= 200 && code < 500;
    if (job->reason.isEmpty() && !httpStatusError)
        job->reason = networkError(reply->error());

    const auto elapsed = job->clock.elapsed();
    QStringList headers;
    for (const auto &header : reply->rawHeaderPairs())
        headers.append(QString::fromLatin1(header.first + ": " + header.second));
    const auto mime = reply->rawHeader("Content-Type").toLower();
    reply->deleteLater();

    if (!job->discard) {
        const auto canSave = job->reason.isEmpty() && status > 0;
        QByteArray checkBody = job->preview;
        if (!job->checks.trimmed().isEmpty() && job->bytes > previewLimit) {
            checkBody.clear();
            if (job->bytes <= checkLimit && job->body->seek(0))
                checkBody = job->body->readAll();
        }
        const auto checks = job->checks.isEmpty() ? QVariantList{} : checkResponse(job->checks, status, elapsed, checkBody);
        const auto complete = job->bytes <= previewLimit;
        QString format;
        const auto preview = previewText(job->preview, mime, complete, format);
        if (canSave) {
            job->body->close();
            job->body->setParent(this);
            files_.insert(job->id, job->body);
        }
        emit completed(job->id, {{"status", status}, {"ms", elapsed}, {"bytes", job->bytes}, {"origin", job->origin},
            {"error", job->reason}, {"headers", headers.join('\n')}, {"body", preview}, {"format", format},
            {"truncated", !complete || (format == "hex" && job->bytes > 512)}, {"canSave", canSave}, {"checks", checks}});
    }
    job->deleteLater();
}

void HttpClient::stop(Job &job, const QString &reason)
{
    job.reason = reason;
    job.reply->abort();
}

void HttpClient::cancel(quint64 id)
{
    if (auto *job = jobs_.value(id))
        stop(*job, QStringLiteral("Запрос отменён."));
}

void HttpClient::discard(quint64 id)
{
    delete files_.take(id);
    if (auto *job = jobs_.value(id)) {
        job->discard = true;
        stop(*job, QStringLiteral("Запрос отменён."));
    }
}

void HttpClient::save(quint64 id, const QString &path)
{
    auto *body = files_.value(id);
    if (!body) {
        emit fileSaved(QStringLiteral("Ответ больше не доступен."));
        return;
    }
    QFile input(body->fileName());
    QSaveFile output(path);
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
        emit fileSaved(QStringLiteral("Не удалось открыть файл для сохранения ответа."));
        return;
    }
    while (!input.atEnd()) {
        const auto bytes = input.read(128 * 1024);
        if (bytes.isEmpty() || output.write(bytes) != bytes.size()) {
            emit fileSaved(QStringLiteral("Не удалось записать ответ."));
            return;
        }
    }
    emit fileSaved(output.commit() ? QString{} : QStringLiteral("Не удалось сохранить ответ."));
}

} // namespace trace
