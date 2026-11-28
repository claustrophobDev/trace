#include "store.h"
#include "request.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QSqlQuery>
#include <QUuid>

namespace trace {
namespace {

const auto collectionFormat = QStringLiteral("trace-collection-v1");
constexpr qint64 maxCollectionSize = 16 * 1024 * 1024;

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

QString nonNull(const QString &value) { return value.isEmpty() ? QStringLiteral("") : value; }

QByteArray encodeDraft(const QVariantMap &draft)
{
    return QJsonDocument(QJsonObject::fromVariantMap(draft)).toJson(QJsonDocument::Compact);
}

QVariantMap decodeDraft(const QVariant &value)
{
    return QJsonDocument::fromJson(value.toByteArray()).object().toVariantMap();
}

} // namespace

Store::~Store()
{
    if (db_.isValid()) {
        const auto name = db_.connectionName();
        db_.close();
        db_ = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }
}

void Store::storageError()
{
    emit message(QStringLiteral("Ошибка локальной базы. Проверьте доступ к папке данных и свободное место."));
}

void Store::open(const QString &path)
{
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) {
        storageError();
        return;
    }
    db_ = QSqlDatabase::addDatabase("QSQLITE", newId());
    db_.setDatabaseName(path);
    if (!db_.open()) {
        storageError();
        return;
    }
    QSqlQuery query(db_);
    const QStringList schema = {
        "PRAGMA journal_mode = WAL",
        "PRAGMA busy_timeout = 3000",
        "CREATE TABLE IF NOT EXISTS nodes (id TEXT PRIMARY KEY, parent TEXT NOT NULL, folder INTEGER NOT NULL,"
        " name TEXT NOT NULL, data BLOB NOT NULL)",
        "CREATE TABLE IF NOT EXISTS environments (name TEXT PRIMARY KEY, data TEXT NOT NULL)",
        "CREATE TABLE IF NOT EXISTS history (id INTEGER PRIMARY KEY, time INTEGER NOT NULL, method TEXT NOT NULL,"
        " origin TEXT NOT NULL, request_id TEXT NOT NULL, status INTEGER NOT NULL, ms INTEGER NOT NULL)"
    };
    for (const auto &statement : schema) {
        if (!query.exec(statement)) {
            storageError();
            return;
        }
    }

    QVariantList nodes, environments, history;
    if (!query.exec("SELECT id,parent,folder,name,data FROM nodes ORDER BY rowid")) {
        storageError();
        return;
    }
    while (query.next())
        nodes.append(QVariantMap{{"id", query.value(0)}, {"parent", query.value(1)}, {"folder", query.value(2).toBool()},
            {"name", query.value(3)}, {"request", decodeDraft(query.value(4))}});
    if (!query.exec("SELECT name,data FROM environments ORDER BY name")) {
        storageError();
        return;
    }
    while (query.next())
        environments.append(QVariantMap{{"name", query.value(0)}, {"fields", query.value(1)}});
    if (!query.exec("SELECT time,method,origin,request_id,status,ms FROM history ORDER BY id DESC LIMIT 250")) {
        storageError();
        return;
    }
    while (query.next())
        history.append(QVariantMap{{"time", query.value(0)}, {"method", query.value(1)}, {"origin", query.value(2)},
            {"requestId", query.value(3)}, {"status", query.value(4)}, {"ms", query.value(5)}});
    emit loaded(nodes, environments, history);
}

bool Store::writeNodes(const QVariantList &nodes)
{
    if (!db_.isOpen() || !db_.transaction())
        return false;
    QSqlQuery query(db_);
    if (!query.prepare("INSERT INTO nodes(id,parent,folder,name,data) VALUES(?,?,?,?,?) "
                       "ON CONFLICT(id) DO UPDATE SET parent=excluded.parent, folder=excluded.folder,"
                       " name=excluded.name, data=excluded.data")) {
        db_.rollback();
        return false;
    }
    for (const auto &entry : nodes) {
        const auto node = entry.toMap();
        const auto folder = node.value("folder").toBool();
        const auto data = folder ? QVariantMap{} : publicDraft(node.value("request").toMap());
        query.bindValue(0, node.value("id"));
        query.bindValue(1, nonNull(node.value("parent").toString()));
        query.bindValue(2, folder);
        query.bindValue(3, node.value("name"));
        query.bindValue(4, encodeDraft(data));
        if (!query.exec()) {
            db_.rollback();
            return false;
        }
    }
    if (db_.commit())
        return true;
    db_.rollback();
    return false;
}

void Store::saveNodes(const QVariantList &nodes)
{
    if (!writeNodes(nodes))
        storageError();
}

void Store::deleteNodes(const QStringList &ids)
{
    if (!db_.isOpen() || !db_.transaction()) {
        storageError();
        return;
    }
    QSqlQuery query(db_);
    if (!query.prepare("DELETE FROM nodes WHERE id=?")) {
        db_.rollback();
        storageError();
        return;
    }
    for (const auto &id : ids) {
        query.bindValue(0, id);
        if (!query.exec()) {
            db_.rollback();
            storageError();
            return;
        }
    }
    if (!db_.commit()) {
        db_.rollback();
        storageError();
    }
}

void Store::saveEnvironment(const QString &name, const QString &fields)
{
    if (!db_.isOpen()) {
        storageError();
        return;
    }
    QSqlQuery query(db_);
    query.prepare("INSERT INTO environments(name,data) VALUES(?,?) ON CONFLICT(name) DO UPDATE SET data=excluded.data");
    query.addBindValue(name);
    query.addBindValue(nonNull(publicFields(fields, '=')));
    if (!query.exec())
        storageError();
}

void Store::deleteEnvironment(const QString &name)
{
    if (!db_.isOpen()) {
        storageError();
        return;
    }
    QSqlQuery query(db_);
    query.prepare("DELETE FROM environments WHERE name=?");
    query.addBindValue(name);
    if (!query.exec())
        storageError();
}

void Store::addHistory(const QString &method, const QString &origin, const QString &requestId, int status, qint64 ms)
{
    if (!db_.isOpen()) {
        storageError();
        return;
    }
    const auto time = QDateTime::currentMSecsSinceEpoch();
    QSqlQuery query(db_);
    query.prepare("INSERT INTO history(time,method,origin,request_id,status,ms) VALUES(?,?,?,?,?,?)");
    query.addBindValue(time);
    query.addBindValue(method);
    query.addBindValue(nonNull(originLabel(QUrl(origin))));
    query.addBindValue(nonNull(requestId));
    query.addBindValue(status);
    query.addBindValue(ms);
    if (!query.exec()) {
        storageError();
        return;
    }
    const auto safeOrigin = originLabel(QUrl(origin));
    emit historyAdded({{"time", time}, {"method", method}, {"origin", safeOrigin},
        {"requestId", requestId}, {"status", status}, {"ms", ms}});
    if (!query.exec("DELETE FROM history WHERE id < (SELECT id FROM history ORDER BY id DESC LIMIT 1 OFFSET 249)"))
        storageError();
}

void Store::clearHistory()
{
    if (!db_.isOpen()) {
        storageError();
        return;
    }
    QSqlQuery query(db_);
    if (!query.exec("DELETE FROM history"))
        storageError();
}

void Store::importCollection(const QString &path)
{
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly) || input.size() > maxCollectionSize) {
        emit message(QStringLiteral("Не удалось открыть коллекцию или она больше 16 МиБ."));
        return;
    }
    const auto root = QJsonDocument::fromJson(input.read(maxCollectionSize + 1)).object();
    const auto rows = root.value("nodes").toArray();
    if (root.value("format").toString() != collectionFormat || rows.isEmpty() || rows.size() > 5000) {
        emit message(QStringLiteral("Неверный формат коллекции Trace."));
        return;
    }

    QHash<QString, QVariantMap> byId;
    QHash<QString, QStringList> children;
    QHash<QString, QString> newIds;
    for (const auto &value : rows) {
        auto node = value.toObject().toVariantMap();
        const auto id = node.value("id").toString();
        const auto name = node.value("name").toString().trimmed();
        if (id.isEmpty() || byId.contains(id) || name.isEmpty() || name.size() > 160) {
            emit message(QStringLiteral("В коллекции есть пустые или повторяющиеся элементы."));
            return;
        }
        node["name"] = name;
        byId.insert(id, node);
        children[node.value("parent").toString()].append(id);
        newIds.insert(id, newId());
    }
    const auto roots = children.value(QString());
    if (roots.size() != 1 || !byId.value(roots.first()).value("folder").toBool()) {
        emit message(QStringLiteral("Файл должен содержать одну коллекцию."));
        return;
    }

    QVariantList importedNodes;
    auto pending = roots;
    QSet<QString> seen;
    for (qsizetype i = 0; i < pending.size(); ++i) {
        const auto id = pending.at(i);
        const auto node = byId.value(id);
        const auto isFolder = node.value("folder").toBool();
        const auto descendants = children.value(id);
        if (seen.contains(id) || (!isFolder && !descendants.isEmpty())) {
            emit message(QStringLiteral("Нарушена структура папок коллекции."));
            return;
        }
        seen.insert(id);
        importedNodes.append(QVariantMap{{"id", newIds.value(id)}, {"parent", newIds.value(node.value("parent").toString())},
            {"folder", isFolder}, {"name", node.value("name")},
            {"request", isFolder ? QVariantMap{} : normalizeDraft(node.value("request").toMap())}});
        pending += descendants;
    }
    if (seen.size() != byId.size()) {
        emit message(QStringLiteral("В коллекции есть элементы вне дерева папок."));
        return;
    }
    if (!writeNodes(importedNodes)) {
        storageError();
        return;
    }
    emit imported(importedNodes);
}

void Store::exportCollection(const QString &path, const QVariantList &nodes, bool includeSecrets)
{
    QJsonArray entries;
    for (const auto &value : nodes) {
        auto node = value.toMap();
        if (!includeSecrets && !node.value("folder").toBool())
            node["request"] = publicDraft(node.value("request").toMap());
        entries.append(QJsonObject::fromVariantMap(node));
    }
    const auto contents = QJsonDocument(QJsonObject{{"format", collectionFormat}, {"nodes", entries}}).toJson();
    QSaveFile output(path);
    if (contents.size() > maxCollectionSize || !output.open(QIODevice::WriteOnly)
        || output.write(contents) != contents.size() || !output.commit()) {
        emit message(QStringLiteral("Не удалось записать коллекцию. Допустимый размер файла — 16 МиБ."));
        return;
    }
    emit message(QStringLiteral("Коллекция сохранена."));
}

} // namespace trace
