#ifndef LEAGUETAB_H
#define LEAGUETAB_H

#include <QWidget>
#include <QNetworkAccessManager>
#include <QHash>
#include <QStringList>
#include <QTimer>

class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QTextEdit;
class QTreeWidget;
class QPushButton;
class QComboBox;
class QSslError;
class QCheckBox;
class QUrl;

// 英雄联盟工具面板：
//  ① 英雄/装备图鉴（内置静态数据浏览）
//  ② 与 LOL 客户端交互：读取 lockfile 获得端口/token，
//     经 HTTPS 本地 API 获取当前登录召唤师信息（无需额外凭据）。
class LeagueTab : public QWidget
{
    Q_OBJECT

public:
    explicit LeagueTab(QWidget *parent = nullptr);

private slots:
    void onChampionSelected(const QString &name);
    void onItemSelected(const QString &name);
    void connectToClient();
    void lookupSummoner();
    void onLockfileFound(const QString &lockfilePath, int port, const QString &password,
                         const QString &protocol);
    void refreshRanked();
    void refreshSession();
    void refreshHistory();
    void refreshFriends();
    void refreshLobby();
    void refreshChampSelect();
    void acceptReadyCheck();
    void refreshLiveApi();
    void onReadyTick();
    void startQueue();
    void stopQueue();
    void refreshChats();
    void refreshMatchDetail();
    void createLobby();
    void refreshCloudHistory();
    void launchClient();
    void browseClientDir();
    void startTclsLogin();
    void browseSkinHost();
    void skinStatus();
    void skinCatalog();
    void skinApply();
    void skinRestore();

private:
    QWidget *buildChampionPage();
    QWidget *buildItemPage();
    QWidget *buildClientPage();
    QWidget *buildLivePage();
    QWidget *buildMatchPage();
    QWidget *buildSkinPage();
    void loadChampionData();
    void loadItemData();
    bool findLockfile(QString *path, int *port, QString *password, QString *protocol);
    bool parseLockfile(const QString &content, int *port, QString *password,
                       QString *protocol);
    void fetch(const QString &apiPath, const QString &lockfileAuth,
               const std::function<void(const QJsonDocument &)> &cb);
    void postLcu(const QString &apiPath,
                 const std::function<void(const QJsonDocument &)> &cb);
    void postLcuBody(const QString &apiPath, const QJsonObject &body,
                     const std::function<void(const QJsonDocument &)> &cb);
    void deleteLcu(const QString &apiPath,
                   const std::function<void(const QJsonDocument &)> &cb);
    void fetchLive(const QString &path,
                   const std::function<void(const QJsonDocument &)> &cb);
    void fetchBearer(const QUrl &url, const QString &bearer,
                     const std::function<void(const QJsonDocument &)> &cb);
    void cloudHistoryAuth(const QString &platform);
    // 客户端启动路径解析：镜像 GameClientExecutablePaths.FindDirectlyIn
    QString findClientExecutable(const QString &directory);
    QString skinHost() const;

    // 图鉴列表 / 详情
    QListWidget *m_champList = nullptr;
    QLabel *m_champTitle = nullptr;
    QLabel *m_champRole = nullptr;
    QLabel *m_champDesc = nullptr;
    QLabel *m_champStats = nullptr;

    QListWidget *m_itemList = nullptr;
    QLabel *m_itemTitle = nullptr;
    QLabel *m_itemType = nullptr;
    QLabel *m_itemCost = nullptr;
    QLabel *m_itemDesc = nullptr;

    // 客户端交互
    QLabel *m_lockStatus = nullptr;
    QLineEdit *m_lockPath = nullptr;
    QPushButton *m_lockConnect = nullptr;
    QLabel *m_summonerName = nullptr;
    QLabel *m_summonerLevel = nullptr;
    QLabel *m_summonerDetail = nullptr;
    QPushButton *m_lookupBtn = nullptr;
    QTextEdit *m_clientLog = nullptr;

    // 客户端启动 / TCLS 自动登录
    QLineEdit *m_clientDir = nullptr;
    QPushButton *m_launchBtn = nullptr;
    QLineEdit *m_tclsUser = nullptr;
    QLineEdit *m_tclsPass = nullptr;
    QComboBox *m_tclsRegion = nullptr;
    QLabel *m_tclsStatus = nullptr;

    // 换肤编排（league-skin-core-host 外部进程）
    QLineEdit *m_skinHostPath = nullptr;
    QLineEdit *m_skinChampId = nullptr;
    QTextEdit *m_skinCatalog = nullptr;
    QLabel *m_skinStatus = nullptr;

    // 对局 & 大厅
    QLabel *m_lobbyLabel = nullptr;
    QLabel *m_champSelectLabel = nullptr;
    QLabel *m_liveLabel = nullptr;
    QCheckBox *m_autoAccept = nullptr;
    QTimer m_readyTimer;
    QComboBox *m_queueCb = nullptr;

    // 实时数据（排位 / 当前对局 / 近期战绩 / 好友）
    QLabel *m_rankLabel = nullptr;
    QLabel *m_sessionLabel = nullptr;
    QLabel *m_historyLabel = nullptr;
    QLabel *m_friendsLabel = nullptr;
    QLabel *m_chatsLabel = nullptr;
    QLabel *m_cloudLabel = nullptr;

    QNetworkAccessManager *m_nam = nullptr;
    QString m_lockAuth;   // "riot:password" base64，供请求头使用
    QString m_lockHost;   // "https://127.0.0.1:port"
    qint64 m_lastGameId = 0; // 最近一场对局的 gameId
    QString m_lockProtocol;
    QString m_puuid;      // 当前登录召唤师 puuid（战绩查询用）
    QString m_summonerId; // 当前登录召唤师 summonerId
};

#endif // LEAGUETAB_H