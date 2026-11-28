#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QThread>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

namespace trace {

class HttpClient;
class SocketClient;
class Store;

class Controller final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)
    Q_PROPERTY(int activeTab READ activeTab NOTIFY activeTabChanged)
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY draftChanged)
    Q_PROPERTY(QVariantMap response READ response NOTIFY responseChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY responseChanged)
    Q_PROPERTY(QVariantList tree READ tree NOTIFY treeChanged)
    Q_PROPERTY(QString selectedNode READ selectedNode NOTIFY treeChanged)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY treeChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QStringList environmentNames READ environmentNames NOTIFY environmentsChanged)
    Q_PROPERTY(int environmentIndex READ environmentIndex NOTIFY environmentsChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool storageReady READ storageReady NOTIFY storageReadyChanged)
    Q_PROPERTY(QString socketState READ socketState NOTIFY socketChanged)
    Q_PROPERTY(QVariantList socketEvents READ socketEvents NOTIFY socketChanged)

public:
    explicit Controller(const QString &databasePath, QObject *parent = nullptr);
    ~Controller() override;

    QVariantList tabs() const;
    int activeTab() const { return activeTab_; }
    QVariantMap draft() const;
    QVariantMap response() const;
    bool busy() const;
    QVariantList tree() const { return visibleNodes_; }
    QString selectedNode() const { return selected_; }
    QString selectedName() const { return nodes_.value(selected_).value("name").toString(); }
    QVariantList history() const { return history_; }
    QStringList environmentNames() const;
    int environmentIndex() const;
    QString status() const { return status_; }
    bool storageReady() const { return ready_; }
    QString socketState() const { return socketState_; }
    QVariantList socketEvents() const { return socketEvents_; }

    Q_INVOKABLE void addTab();
    Q_INVOKABLE void selectTab(int index);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void setField(const QString &key, const QVariant &value);
    Q_INVOKABLE void chooseBodyFile(const QUrl &file);
    Q_INVOKABLE void sendRequest();
    Q_INVOKABLE void cancelRequest();
    Q_INVOKABLE void saveResponse(const QUrl &file);
    Q_INVOKABLE void importCurlCommand(const QString &command);

    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void openNode(const QString &id);
    Q_INVOKABLE void toggleFolder(const QString &id);
    Q_INVOKABLE void createFolder(const QString &name, bool collection);
    Q_INVOKABLE void renameSelected(const QString &name);
    Q_INVOKABLE void removeSelected();
    Q_INVOKABLE void saveRequest();
    Q_INVOKABLE void importCollection(const QUrl &file);
    Q_INVOKABLE void exportCollection(const QUrl &file, bool includeSecrets);
    Q_INVOKABLE void openHistory(int index);
    Q_INVOKABLE void clearHistory();

    Q_INVOKABLE void selectEnvironment(int index);
    Q_INVOKABLE QString environmentFields(const QString &name) const;
    Q_INVOKABLE void saveEnvironment(const QString &name, const QString &fields);
    Q_INVOKABLE void deleteEnvironment(const QString &name);

    Q_INVOKABLE void openSocket(const QString &url);
    Q_INVOKABLE void closeSocket();
    Q_INVOKABLE void sendSocket(const QString &text);
    Q_INVOKABLE void clearSocketEvents();

signals:
    void tabsChanged();
    void activeTabChanged();
    void draftChanged();
    void responseChanged();
    void treeChanged();
    void historyChanged();
    void environmentsChanged();
    void statusChanged();
    void storageReadyChanged();
    void socketChanged();

private:
    struct Tab {
        QVariantMap draft;
        QVariantMap response;
        QString savedId;
        quint64 job = 0;
        bool pending = false;
    };

    void setStatus(const QString &message);
    void insertTab(QVariantMap values, const QString &savedId = {});
    void currentTabChanged(bool listChanged);
    void acceptNodes(const QVariantList &nodes);
    void rebuildTree();
    QString selectedFolder() const;
    QVariantList subtree(const QString &id) const;
    void requestFinished(quint64 job, const QVariantMap &result);
    void addSocketEvent(const QString &kind, const QString &text);

    QThread networkThread_, storageThread_;
    HttpClient *http_;
    SocketClient *socket_;
    Store *store_;
    QList<Tab> tabs_;
    int activeTab_ = 0;
    quint64 nextJob_ = 1;
    QHash<QString, QVariantMap> nodes_;
    QStringList nodeOrder_;
    QSet<QString> expanded_;
    QVariantList visibleNodes_, history_, socketEvents_;
    QMap<QString, QString> environments_;
    QString environment_, search_, selected_;
    QString status_ = QStringLiteral("Готово");
    QString socketState_ = QStringLiteral("idle");
    bool ready_ = false;
};

} // namespace trace
