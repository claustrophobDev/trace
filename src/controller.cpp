#include "controller.h"
#include "httpclient.h"
#include "request.h"
#include "socketclient.h"
#include "store.h"

#include <QDateTime>
#include <QMetaObject>
#include <QUuid>

namespace trace {
namespace {

template<class Worker, class Action>
void post(Worker *worker, Action action)
{
    QMetaObject::invokeMethod(worker, [worker, action = std::move(action)] { action(*worker); }, Qt::QueuedConnection);
}

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

} // namespace

Controller::Controller(const QString &databasePath, QObject *parent)
    : QObject(parent), http_(new HttpClient), socket_(new SocketClient), store_(new Store)
{
    http_->moveToThread(&networkThread_);
    socket_->moveToThread(&networkThread_);
    store_->moveToThread(&storageThread_);
    connect(&networkThread_, &QThread::finished, http_, &QObject::deleteLater);
    connect(&networkThread_, &QThread::finished, socket_, &QObject::deleteLater);
    connect(&storageThread_, &QThread::finished, store_, &QObject::deleteLater);

    connect(http_, &HttpClient::completed, this, &Controller::requestFinished);
    connect(http_, &HttpClient::downloaded, this, [this](quint64 job, qint64 bytes) {
        for (qsizetype index = 0; index < tabs_.size(); ++index) {
            auto &tab = tabs_[index];
            if (tab.job != job || !tab.pending)
                continue;
            tab.response["bytes"] = bytes;
            if (index == activeTab_)
                emit responseChanged();
            break;
        }
    });
    connect(http_, &HttpClient::fileSaved, this, [this](const QString &error) {
        setStatus(error.isEmpty() ? QStringLiteral("Ответ сохранён.") : error);
    });
    connect(socket_, &SocketClient::state, this, [this](const QString &state) {
        socketState_ = state;
        emit socketChanged();
    });
    connect(socket_, &SocketClient::event, this, &Controller::addSocketEvent);
    connect(store_, &Store::message, this, &Controller::setStatus);
    connect(store_, &Store::loaded, this, [this](const QVariantList &nodes, const QVariantList &environments,
                                                 const QVariantList &history) {
        ready_ = true;
        acceptNodes(nodes);
        for (const auto &entry : environments) {
            const auto env = entry.toMap();
            environments_.insert(env.value("name").toString(), env.value("fields").toString());
        }
        history_ = history;
        emit storageReadyChanged();
        emit environmentsChanged();
        emit historyChanged();
    });
    connect(store_, &Store::imported, this, [this](const QVariantList &nodes) {
        selected_ = nodes.first().toMap().value("id").toString();
        acceptNodes(nodes);
        setStatus(QStringLiteral("Коллекция импортирована."));
    });
    connect(store_, &Store::historyAdded, this, [this](const QVariantMap &entry) {
        history_.prepend(entry);
        if (history_.size() > 250)
            history_.removeLast();
        emit historyChanged();
    });

    networkThread_.setObjectName("Trace Network");
    storageThread_.setObjectName("Trace SQLite");
    networkThread_.start();
    storageThread_.start();
    post(store_, [databasePath](Store &store) { store.open(databasePath); });
    addTab();
}

Controller::~Controller()
{
    networkThread_.quit();
    // Завершаем уже поставленные в очередь записи перед закрытием SQLite.
    QMetaObject::invokeMethod(store_, [] {}, Qt::BlockingQueuedConnection);
    storageThread_.quit();
    networkThread_.wait();
    storageThread_.wait();
}

QVariantList Controller::tabs() const
{
    QVariantList result;
    for (const auto &tab : tabs_) {
        auto label = tab.draft.value("name").toString().trimmed();
        if (label.isEmpty())
            label = QStringLiteral("Новый запрос");
        result.append(QVariantMap{{"label", label}, {"method", tab.draft.value("method")}, {"busy", tab.pending}});
    }
    return result;
}

QVariantMap Controller::draft() const { return tabs_.at(activeTab_).draft; }
QVariantMap Controller::response() const { return tabs_.at(activeTab_).response; }
bool Controller::busy() const { return tabs_.at(activeTab_).pending; }

void Controller::setStatus(const QString &message)
{
    status_ = message;
    emit statusChanged();
}

void Controller::currentTabChanged(bool listChanged)
{
    if (listChanged)
        emit tabsChanged();
    emit activeTabChanged();
    emit draftChanged();
    emit responseChanged();
}

void Controller::insertTab(QVariantMap values, const QString &savedId)
{
    if (tabs_.size() >= 40) {
        setStatus(QStringLiteral("Закройте одну из 40 открытых вкладок."));
        return;
    }
    tabs_.append({normalizeDraft(values), {}, savedId});
    activeTab_ = int(tabs_.size()) - 1;
    currentTabChanged(true);
}

void Controller::addTab() { insertTab(newDraft()); }

void Controller::selectTab(int index)
{
    if (index < 0 || index >= tabs_.size() || index == activeTab_)
        return;
    activeTab_ = index;
    const auto id = tabs_.at(index).savedId;
    if (!id.isEmpty() && id != selected_) {
        selected_ = id;
        emit treeChanged();
    }
    currentTabChanged(false);
}

void Controller::closeTab(int index)
{
    if (index < 0 || index >= tabs_.size())
        return;
    const auto job = tabs_.at(index).job;
    if (job != 0)
        post(http_, [job](HttpClient &http) { http.discard(job); });
    tabs_.removeAt(index);
    if (tabs_.isEmpty()) {
        addTab();
        return;
    }
    if (index < activeTab_ || activeTab_ >= tabs_.size())
        --activeTab_;
    currentTabChanged(true);
}

void Controller::setField(const QString &key, const QVariant &value)
{
    auto &draft = tabs_[activeTab_].draft;
    if (!draft.contains(key) || draft.value(key) == value)
        return;
    draft[key] = value;
    emit draftChanged();
    if (key == "name" || key == "method")
        emit tabsChanged();
}

void Controller::chooseBodyFile(const QUrl &file)
{
    if (file.isLocalFile())
        setField("bodyFile", file.toLocalFile());
}

void Controller::sendRequest()
{
    auto &tab = tabs_[activeTab_];
    if (tab.pending)
        return;
    if (tab.job != 0) {
        const auto previous = tab.job;
        post(http_, [previous](HttpClient &http) { http.discard(previous); });
    }
    const auto job = nextJob_++;
    tab.job = job;
    tab.pending = true;
    tab.response = {};
    const auto values = tab.draft;
    const auto environment = environments_.value(environment_);
    tab.response["method"] = values.value("method");
    post(http_, [job, values, environment](HttpClient &http) { http.send(job, values, environment); });
    emit tabsChanged();
    emit responseChanged();
}

void Controller::cancelRequest()
{
    if (const auto &tab = tabs_.at(activeTab_); tab.pending) {
        const auto job = tab.job;
        post(http_, [job](HttpClient &http) { http.cancel(job); });
    }
}

void Controller::saveResponse(const QUrl &file)
{
    const auto &tab = tabs_.at(activeTab_);
    if (!file.isLocalFile() || !tab.response.value("canSave").toBool())
        return;
    const auto job = tab.job;
    const auto path = file.toLocalFile();
    post(http_, [job, path](HttpClient &http) { http.save(job, path); });
}

void Controller::requestFinished(quint64 job, const QVariantMap &result)
{
    for (qsizetype index = 0; index < tabs_.size(); ++index) {
        auto &tab = tabs_[index];
        if (tab.job != job)
            continue;
        const auto method = tab.response.value("method").toString();
        tab.pending = false;
        tab.response = result;
        const auto origin = result.value("origin").toString();
        if (ready_ && !origin.isEmpty()) {
            const auto id = tab.savedId;
            const auto status = result.value("status").toInt();
            const auto ms = result.value("ms").toLongLong();
            post(store_, [method, origin, id, status, ms](Store &store) { store.addHistory(method, origin, id, status, ms); });
        }
        emit tabsChanged();
        if (index == activeTab_)
            emit responseChanged();
        return;
    }
    post(http_, [job](HttpClient &http) { http.discard(job); });
}

void Controller::importCurlCommand(const QString &command)
{
    auto result = importCurl(command);
    if (!result.error.isEmpty())
        setStatus(result.error);
    else
        insertTab(std::move(result.draft));
}

void Controller::acceptNodes(const QVariantList &nodes)
{
    for (const auto &entry : nodes) {
        const auto node = entry.toMap();
        const auto id = node.value("id").toString();
        if (!nodes_.contains(id))
            nodeOrder_.append(id);
        nodes_.insert(id, node);
        if (node.value("folder").toBool() && node.value("parent").toString().isEmpty())
            expanded_.insert(id);
    }
    rebuildTree();
}

void Controller::search(const QString &text)
{
    search_ = text.trimmed();
    rebuildTree();
}

void Controller::rebuildTree()
{
    QHash<QString, QStringList> children;
    QSet<QString> matches;
    for (const auto &id : nodeOrder_) {
        const auto &node = nodes_[id];
        children[node.value("parent").toString()].append(id);
        if (!search_.isEmpty() && (node.value("name").toString().contains(search_, Qt::CaseInsensitive)
            || node.value("request").toMap().value("url").toString().contains(search_, Qt::CaseInsensitive))) {
            QString ancestor = id;
            while (!ancestor.isEmpty() && !matches.contains(ancestor)) {
                matches.insert(ancestor);
                ancestor = nodes_.value(ancestor).value("parent").toString();
            }
        }
    }
    visibleNodes_.clear();
    QList<QPair<QString, int>> pending;
    const auto appendChildren = [&](const QString &parent, int depth) {
        const auto rows = children.value(parent);
        for (auto it = rows.crbegin(); it != rows.crend(); ++it)
            pending.append({*it, depth});
    };
    appendChildren({}, 0);
    while (!pending.isEmpty()) {
        const auto [id, depth] = pending.takeLast();
        if (!search_.isEmpty() && !matches.contains(id))
            continue;
        const auto &node = nodes_[id];
        const auto folder = node.value("folder").toBool();
        const auto expanded = folder && (expanded_.contains(id) || !search_.isEmpty());
        visibleNodes_.append(QVariantMap{{"id", id}, {"label", node.value("name")}, {"folder", folder},
            {"depth", depth}, {"expanded", expanded}, {"method", node.value("request").toMap().value("method")}});
        if (expanded)
            appendChildren(id, depth + 1);
    }
    emit treeChanged();
}

void Controller::openNode(const QString &id)
{
    if (!nodes_.contains(id))
        return;
    selected_ = id;
    emit treeChanged();
    const auto node = nodes_.value(id);
    if (node.value("folder").toBool())
        return;
    for (qsizetype index = 0; index < tabs_.size(); ++index) {
        if (tabs_.at(index).savedId == id) {
            selectTab(int(index));
            return;
        }
    }
    insertTab(node.value("request").toMap(), id);
}

void Controller::toggleFolder(const QString &id)
{
    if (!nodes_.value(id).value("folder").toBool())
        return;
    selected_ = id;
    if (!expanded_.remove(id))
        expanded_.insert(id);
    rebuildTree();
}

QString Controller::selectedFolder() const
{
    const auto node = nodes_.value(selected_);
    return node.value("folder").toBool() ? selected_ : node.value("parent").toString();
}

void Controller::createFolder(const QString &name, bool collection)
{
    const auto title = name.trimmed();
    if (!ready_ || title.isEmpty() || title.size() > 160) {
        setStatus(QStringLiteral("Укажите название до 160 символов."));
        return;
    }
    const auto parent = collection ? QString() : selectedFolder();
    if (!collection && parent.isEmpty()) {
        setStatus(QStringLiteral("Выберите коллекцию или папку."));
        return;
    }
    selected_ = newId();
    const QVariantList batch{QVariantMap{{"id", selected_}, {"parent", parent}, {"folder", true}, {"name", title}}};
    expanded_.insert(parent);
    acceptNodes(batch);
    post(store_, [batch](Store &store) { store.saveNodes(batch); });
}

void Controller::renameSelected(const QString &name)
{
    const auto title = name.trimmed();
    if (!ready_ || title.isEmpty() || title.size() > 160 || !nodes_.contains(selected_))
        return;
    auto &node = nodes_[selected_];
    node["name"] = title;
    if (!node.value("folder").toBool()) {
        auto request = node.value("request").toMap();
        request["name"] = title;
        node["request"] = request;
        for (auto &tab : tabs_)
            if (tab.savedId == selected_)
                tab.draft["name"] = title;
        emit draftChanged();
        emit tabsChanged();
    }
    const QVariantList batch{node};
    rebuildTree();
    post(store_, [batch](Store &store) { store.saveNodes(batch); });
}

QVariantList Controller::subtree(const QString &id) const
{
    QVariantList result;
    if (!nodes_.contains(id))
        return result;
    QHash<QString, QStringList> children;
    for (const auto &key : nodeOrder_)
        children[nodes_.value(key).value("parent").toString()].append(key);
    QStringList pending{id};
    for (qsizetype index = 0; index < pending.size(); ++index) {
        const auto key = pending.at(index);
        result.append(nodes_.value(key));
        pending += children.value(key);
    }
    return result;
}

void Controller::removeSelected()
{
    if (!ready_ || !nodes_.contains(selected_))
        return;
    auto removed = subtree(selected_);
    selected_ = nodes_.value(selected_).value("parent").toString();
    QStringList ids;
    for (const auto &entry : removed) {
        const auto id = entry.toMap().value("id").toString();
        ids.append(id);
        nodes_.remove(id);
        nodeOrder_.removeAll(id);
        expanded_.remove(id);
    }
    for (auto &tab : tabs_)
        if (ids.contains(tab.savedId))
            tab.savedId.clear();
    rebuildTree();
    post(store_, [ids](Store &store) { store.deleteNodes(ids); });
}

void Controller::saveRequest()
{
    if (!ready_)
        return;
    auto &tab = tabs_[activeTab_];
    auto values = normalizeDraft(tab.draft);
    auto name = values.value("name").toString().trimmed().left(160);
    if (name.isEmpty())
        name = QStringLiteral("Запрос %1").arg(values.value("method").toString());

    QVariantList batch;
    const auto existing = nodes_.value(tab.savedId);
    auto parent = existing.isEmpty() ? selectedFolder() : existing.value("parent").toString();
    if (parent.isEmpty()) {
        const auto newCollection = newId();
        batch.append(QVariantMap{{"id", newCollection}, {"parent", QString{}}, {"folder", true},
            {"name", QStringLiteral("Моя коллекция")}});
        parent = newCollection;
    }
    if (existing.isEmpty())
        tab.savedId = newId();
    selected_ = tab.savedId;
    values["name"] = name;
    tab.draft = values;
    batch.append(QVariantMap{{"id", tab.savedId}, {"parent", parent}, {"folder", false}, {"name", name}, {"request", values}});
    expanded_.insert(parent);
    acceptNodes(batch);
    emit draftChanged();
    emit tabsChanged();
    setStatus(QStringLiteral("Запрос сохранён в коллекцию."));
    post(store_, [batch](Store &store) { store.saveNodes(batch); });
}

void Controller::importCollection(const QUrl &file)
{
    if (ready_ && file.isLocalFile()) {
        const auto path = file.toLocalFile();
        post(store_, [path](Store &store) { store.importCollection(path); });
    }
}

void Controller::exportCollection(const QUrl &file, bool includeSecrets)
{
    if (!file.isLocalFile())
        return;
    auto root = selectedFolder();
    while (!root.isEmpty()) {
        const auto parent = nodes_.value(root).value("parent").toString();
        if (parent.isEmpty())
            break;
        root = parent;
    }
    if (root.isEmpty()) {
        setStatus(QStringLiteral("Выберите коллекцию для экспорта."));
        return;
    }
    const auto nodes = subtree(root);
    const auto path = file.toLocalFile();
    post(store_, [path, nodes, includeSecrets](Store &store) { store.exportCollection(path, nodes, includeSecrets); });
}

void Controller::openHistory(int index)
{
    if (index < 0 || index >= history_.size())
        return;
    const auto entry = history_.at(index).toMap();
    const auto id = entry.value("requestId").toString();
    if (nodes_.contains(id)) {
        openNode(id);
    } else {
        auto values = newDraft();
        values["method"] = entry.value("method");
        values["url"] = entry.value("origin");
        insertTab(values);
    }
}

void Controller::clearHistory()
{
    history_.clear();
    emit historyChanged();
    post(store_, [](Store &store) { store.clearHistory(); });
}

QStringList Controller::environmentNames() const
{
    auto names = environments_.keys();
    names.prepend(QStringLiteral("Без окружения"));
    return names;
}

int Controller::environmentIndex() const
{
    if (environment_.isEmpty())
        return 0;
    return int(environments_.keys().indexOf(environment_)) + 1;
}

void Controller::selectEnvironment(int index)
{
    if (index < 0 || index > environments_.size())
        return;
    const auto name = index == 0 ? QString() : environments_.keys().at(index - 1);
    if (name != environment_) {
        environment_ = name;
        emit environmentsChanged();
    }
}

QString Controller::environmentFields(const QString &name) const { return environments_.value(name); }

void Controller::saveEnvironment(const QString &name, const QString &fields)
{
    const auto key = name.trimmed();
    if (!ready_ || key.isEmpty() || key.size() > 160 || key == QStringLiteral("Без окружения")) {
        setStatus(QStringLiteral("Укажите имя окружения."));
        return;
    }
    QString error;
    parseFields(fields, '=', error);
    if (!error.isEmpty()) {
        setStatus(error);
        return;
    }
    environments_[key] = fields;
    environment_ = key;
    emit environmentsChanged();
    setStatus(QStringLiteral("Окружение сохранено."));
    post(store_, [key, fields](Store &store) { store.saveEnvironment(key, fields); });
}

void Controller::deleteEnvironment(const QString &name)
{
    if (!environments_.remove(name))
        return;
    if (environment_ == name)
        environment_.clear();
    emit environmentsChanged();
    post(store_, [name](Store &store) { store.deleteEnvironment(name); });
}

void Controller::openSocket(const QString &url) { post(socket_, [url](SocketClient &socket) { socket.open(url); }); }
void Controller::closeSocket() { post(socket_, [](SocketClient &socket) { socket.close(); }); }
void Controller::sendSocket(const QString &text) { post(socket_, [text](SocketClient &socket) { socket.send(text); }); }

void Controller::clearSocketEvents()
{
    socketEvents_.clear();
    emit socketChanged();
}

void Controller::addSocketEvent(const QString &kind, const QString &text)
{
    socketEvents_.prepend(QVariantMap{{"kind", kind}, {"text", text}, {"time", QTime::currentTime().toString("HH:mm:ss")}});
    if (socketEvents_.size() > 200)
        socketEvents_.removeLast();
    emit socketChanged();
}

} // namespace trace
