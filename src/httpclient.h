#pragma once

#include <QObject>
#include <QHash>
#include <QVariantMap>

class QNetworkAccessManager;
class QTemporaryFile;

namespace trace {

class HttpClient final : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    void send(quint64 id, const QVariantMap &draft, const QString &environment);
    void cancel(quint64 id);
    void discard(quint64 id);
    void save(quint64 id, const QString &path);

signals:
    void completed(quint64 id, const QVariantMap &result);
    void downloaded(quint64 id, qint64 bytes);
    void fileSaved(const QString &error);

private:
    struct Job;
    bool readBody(Job &job);
    void finish(Job *job);
    void stop(Job &job, const QString &reason);

    QNetworkAccessManager *manager_ = nullptr;
    QHash<quint64, Job *> jobs_;
    QHash<quint64, QTemporaryFile *> files_;
};

} // namespace trace
