#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace trace {

class Store final : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    ~Store() override;

    void open(const QString &path);
    void saveNodes(const QVariantList &nodes);
    void deleteNodes(const QStringList &ids);
    void saveEnvironment(const QString &name, const QString &fields);
    void deleteEnvironment(const QString &name);
    void addHistory(const QString &method, const QString &origin, const QString &requestId, int status, qint64 ms);
    void clearHistory();
    void importCollection(const QString &path);
    void exportCollection(const QString &path, const QVariantList &nodes, bool includeSecrets);

signals:
    void loaded(const QVariantList &nodes, const QVariantList &environments, const QVariantList &history);
    void imported(const QVariantList &nodes);
    void historyAdded(const QVariantMap &entry);
    void message(const QString &text);

private:
    bool writeNodes(const QVariantList &nodes);
    void storageError();

    QSqlDatabase db_;
};

} // namespace trace
