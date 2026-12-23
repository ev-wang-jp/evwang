#include "leaguetab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QTreeWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QTextEdit>
#include <QSplitter>
#include <QTabWidget>
#include <QGroupBox>
#include <QFont>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <QSslError>
#include <QNetworkAccessManager>
#include <QByteArray>
#include <QUrl>
#include <QTimer>
#include <QMessageBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QCheckBox>
#include <QProcess>
#include <QThread>
#include <QFileDialog>
#include <functional>
#ifdef Q_OS_WIN
#include <windows.h>
#include <oleauto.h>
#include <uiautomationclient.h>
#pragma comment(lib, "ole32")
#pragma comment(lib, "uiautomationcore")
#endif

namespace {

// 忽略自签证书（LCU 使用自签名 HTTPS）
bool s_ignoreCertErrors = true;

// 从 JSON 取字符串（兼容数字/文本字段）
QString jsonStr(const QJsonObject &o, const QString &key)
{
    const QJsonValue v = o.value(key);
    if (v.isDouble())
        return QString::number(v.toInt());
    if (v.isString())
        return v.toString();
    return QString();
}

// 对局模式代码 -> 中文名
QString modeName(const QString &code)
{
    if (code == "CLASSIC")  return "召唤师峡谷";
    if (code == "ARAM")     return "极地大乱斗";
    if (code == "URF")      return "无限火力";
    if (code == "ARURF")    return "无限火力(随机)";
    if (code == "TUTORIAL") return "训练模式";
    if (code == "PRACTICETOOL") return "练习模式";
    return code.isEmpty() ? "未知模式" : code;
}

// 英雄静态数据：名称 / 定位 / 一句话背景 / 属性
struct ChampInfo {
    const char *name;
    const char *role;
    const char *desc;
    const char *stats;
};
// 哨兵项避免零长数组（标准 C++/MSVC 不支持 [0]）；kChampCount 扣掉哨兵后仍为 0
const ChampInfo kChampions[] = { {nullptr, nullptr, nullptr, nullptr} };

constexpr int kChampCount = int(sizeof(kChampions) / sizeof(kChampions[0])) - 1;

// 装备静态数据：标题 / 类型 / 价格 / 效果
struct ItemInfo {
    const char *name;
    const char *type;
    const char *cost;
    const char *desc;
};
const ItemInfo kItems[] = { {nullptr, nullptr, nullptr, nullptr} };
constexpr int kItemCount = int(sizeof(kItems) / sizeof(kItems[0])) - 1;

} // namespace

LeagueTab::LeagueTab(QWidget *parent)
    : QWidget(parent)
    , m_nam(new QNetworkAccessManager(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    auto *title = new QLabel("英雄联盟");
    QFont f = title->font();
    f.setPointSizeF(15);
    f.setBold(true);
    title->setFont(f);
    root->addWidget(title);

    auto *tabs = new QTabWidget;
    tabs->addTab(buildChampionPage(), "英雄图鉴");
    tabs->addTab(buildItemPage(), "装备图鉴");
    tabs->addTab(buildClientPage(), "客户端交互");
    tabs->addTab(buildLivePage(), "实时数据");
    tabs->addTab(buildMatchPage(), "对局 & 大厅");
    tabs->addTab(buildSkinPage(), "换肤工具");
    root->addWidget(tabs, 1);

    loadChampionData();
    loadItemData();
}

void LeagueTab::loadChampionData()
{
    if (!m_champList)
        return;
    for (int i = 0; i < kChampCount; ++i)
        m_champList->addItem(QString::fromUtf8(kChampions[i].name));
    if (m_champList->count())
        m_champList->setCurrentRow(0);
}

void LeagueTab::loadItemData()
{
    if (!m_itemList)
        return;
    for (int i = 0; i < kItemCount; ++i)
        m_itemList->addItem(QString::fromUtf8(kItems[i].name));
    if (m_itemList->count())
        m_itemList->setCurrentRow(0);
}

QWidget *LeagueTab::buildChampionPage()
{
    auto *page = new QWidget;
    auto *row = new QHBoxLayout(page);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(12);

    m_champList = new QListWidget;
    m_champList->setMinimumWidth(140);
    m_champList->setStyleSheet(
        "QListWidget{background:#1b2027;border:1px solid #2a323b;border-radius:8px;}"
        "QListWidget::item{padding:8px;border-radius:4px;}"
        "QListWidget::item:selected{background:#4a9eff;color:#fff;}");
    row->addWidget(m_champList);

    auto *right = new QWidget;
    auto *col = new QVBoxLayout(right);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    m_champTitle = new QLabel("—");
    QFont tf = m_champTitle->font();
    tf.setPointSizeF(16);
    tf.setBold(true);
    m_champTitle->setFont(tf);
    col->addWidget(m_champTitle);

    m_champRole = new QLabel("—");
    m_champRole->setStyleSheet(
        "color:#ffffff;background:#4a9eff;padding:3px 10px;border-radius:10px;");
    m_champRole->setFixedHeight(24);
    col->addWidget(m_champRole);

    m_champDesc = new QLabel("—");
    m_champDesc->setWordWrap(true);
    m_champDesc->setStyleSheet("color:#cfd8e3;");
    col->addWidget(m_champDesc);

    m_champStats = new QLabel("—");
    m_champStats->setWordWrap(true);
    m_champStats->setStyleSheet(
        "background:#10151a;border:1px solid #2a323b;border-radius:6px;"
        "padding:10px;color:#9fb0c0;");
    col->addWidget(m_champStats);

    col->addStretch(1);
    row->addWidget(right, 1);

    connect(m_champList, &QListWidget::currentTextChanged,
            this, &LeagueTab::onChampionSelected);
    return page;
}

void LeagueTab::onChampionSelected(const QString &name)
{
    for (int i = 0; i < kChampCount; ++i) {
        if (QString::fromUtf8(kChampions[i].name) == name) {
            m_champTitle->setText(name);
            m_champRole->setText(QString::fromUtf8(kChampions[i].role));
            m_champDesc->setText(QString::fromUtf8(kChampions[i].desc));
            m_champStats->setText(QString::fromUtf8(kChampions[i].stats));
            return;
        }
    }
}

QWidget *LeagueTab::buildItemPage()
{
    auto *page = new QWidget;
    auto *row = new QHBoxLayout(page);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(12);

    m_itemList = new QListWidget;
    m_itemList->setMinimumWidth(150);
    m_itemList->setStyleSheet(
        "QListWidget{background:#1b2027;border:1px solid #2a323b;border-radius:8px;}"
        "QListWidget::item{padding:8px;border-radius:4px;}"
        "QListWidget::item:selected{background:#4a9eff;color:#fff;}");
    row->addWidget(m_itemList);

    auto *right = new QWidget;
    auto *col = new QVBoxLayout(right);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    m_itemTitle = new QLabel("—");
    QFont tf = m_itemTitle->font();
    tf.setPointSizeF(16);
    tf.setBold(true);
    m_itemTitle->setFont(tf);
    col->addWidget(m_itemTitle);

    auto *meta = new QHBoxLayout;
    m_itemType = new QLabel("—");
    m_itemCost = new QLabel("—");
    for (auto *l : {m_itemType, m_itemCost}) {
        l->setStyleSheet("background:#262e37;padding:3px 10px;border-radius:10px;color:#9fd6b0;");
        l->setFixedHeight(24);
    }
    meta->addWidget(m_itemType);
    meta->addWidget(m_itemCost);
    meta->addStretch(1);
    col->addLayout(meta);

    m_itemDesc = new QLabel("—");
    m_itemDesc->setWordWrap(true);
    m_itemDesc->setStyleSheet(
        "background:#10151a;border:1px solid #2a323b;border-radius:6px;"
        "padding:12px;color:#e8eef5;font-size:14px;");
    col->addWidget(m_itemDesc);

    col->addStretch(1);
    row->addWidget(right, 1);

    connect(m_itemList, &QListWidget::currentTextChanged,
            this, &LeagueTab::onItemSelected);
    return page;
}

void LeagueTab::onItemSelected(const QString &name)
{
    for (int i = 0; i < kItemCount; ++i) {
        if (QString::fromUtf8(kItems[i].name) == name) {
            m_itemTitle->setText(name);
            m_itemType->setText(QString::fromUtf8(kItems[i].type));
            m_itemCost->setText(QString("￥%1").arg(QString::fromUtf8(kItems[i].cost)));
            m_itemDesc->setText(QString::fromUtf8(kItems[i].desc));
            return;
        }
    }
}

QWidget *LeagueTab::buildClientPage()
{
    auto *page = new QWidget;
    auto *col = new QVBoxLayout(page);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    auto *g = new QGroupBox("LCU 客户端连接");
    auto *gl = new QVBoxLayout(g);

    auto *desc = new QLabel("通过读取《英雄联盟》客户端的 lockfile 获得本地端口与密钥，"
                            "再用 HTTPS 调用客户端本地 API 获取当前登录召唤师信息。");
    desc->setWordWrap(true);
    desc->setStyleSheet("color:#8b95a1;");
    gl->addWidget(desc);

    auto *pathRow = new QHBoxLayout;
    m_lockPath = new QLineEdit;
    m_lockPath->setPlaceholderText("lockfile 路径（留空则自动扫描常见安装目录）");
    m_lockPath->setStyleSheet("QLineEdit{background:#171d24;border:1px solid #2a323b;"
                              "border-radius:6px;padding:8px;}");
    pathRow->addWidget(m_lockPath, 1);

    m_lockConnect = new QPushButton("连接客户端");
    m_lockConnect->setCursor(Qt::PointingHandCursor);
    pathRow->addWidget(m_lockConnect);
    gl->addLayout(pathRow);

    m_lockStatus = new QLabel("未连接");
    m_lockStatus->setStyleSheet("color:#58c49a;");
    gl->addWidget(m_lockStatus);
    col->addWidget(g);

    auto *summoner = new QGroupBox("召唤师信息");
    auto *sl = new QVBoxLayout(summoner);
    auto *rowN = new QHBoxLayout;
    rowN->addWidget(new QLabel("召唤师："));
    m_summonerName = new QLabel("—");
    m_summonerName->setStyleSheet("color:#dfe6ee;font-weight:bold;font-size:15px;");
    rowN->addWidget(m_summonerName);
    rowN->addStretch(1);
    sl->addLayout(rowN);

    auto *rowL = new QHBoxLayout;
    rowL->addWidget(new QLabel("等级："));
    m_summonerLevel = new QLabel("—");
    m_summonerLevel->setStyleSheet("color:#dfe6ee;");
    rowL->addWidget(m_summonerLevel);
    rowL->addStretch(1);
    sl->addLayout(rowL);

    m_summonerDetail = new QLabel("");
    m_summonerDetail->setWordWrap(true);
    m_summonerDetail->setStyleSheet("color:#8b95a1;");
    sl->addWidget(m_summonerDetail);

    m_lookupBtn = new QPushButton("获取召唤师信息");
    m_lookupBtn->setCursor(Qt::PointingHandCursor);
    m_lookupBtn->setEnabled(false);
    sl->addWidget(m_lookupBtn, 0, Qt::AlignRight);
    col->addWidget(summoner);

    m_clientLog = new QTextEdit;
    m_clientLog->setReadOnly(true);
    m_clientLog->setPlaceholderText("客户端交互日志…");
    m_clientLog->setStyleSheet("QTextEdit{background:#10151a;border:1px solid #2a323b;"
                               "border-radius:6px;color:#cfe3d8;}");
    col->addWidget(m_clientLog, 1);

    connect(m_lockConnect, &QPushButton::clicked, this, &LeagueTab::connectToClient);
    connect(m_lookupBtn, &QPushButton::clicked, this, &LeagueTab::lookupSummoner);

    // 客户端启动 / TCLS 自动登录
    auto *launch = new QGroupBox("启动游戏客户端");
    auto *ll = new QVBoxLayout(launch);
    auto *dirRow = new QHBoxLayout;
    m_clientDir = new QLineEdit;
    m_clientDir->setPlaceholderText("游戏安装目录（含 TCLS\\client.exe 或 LeagueClient.exe，留空自动扫描）");
    m_clientDir->setStyleSheet("QLineEdit{background:#171d24;border:1px solid #2a323b;"
                               "border-radius:6px;padding:8px;}");
    dirRow->addWidget(m_clientDir, 1);
    auto *browseDir = new QPushButton("浏览…");
    browseDir->setCursor(Qt::PointingHandCursor);
    dirRow->addWidget(browseDir);
    connect(browseDir, &QPushButton::clicked, this, &LeagueTab::browseClientDir);
    ll->addLayout(dirRow);

    m_launchBtn = new QPushButton("启动客户端（先 TCLS 后 LeagueClient）");
    m_launchBtn->setCursor(Qt::PointingHandCursor);
    ll->addWidget(m_launchBtn, 0, Qt::AlignRight);
    connect(m_launchBtn, &QPushButton::clicked, this, &LeagueTab::launchClient);
    col->addWidget(launch);

    auto *tcls = new QGroupBox("TCLS 自动登录");
    auto *tl = new QVBoxLayout(tcls);
    auto *uRow = new QHBoxLayout;
    uRow->addWidget(new QLabel("账号："));
    m_tclsUser = new QLineEdit;
    m_tclsUser->setPlaceholderText("QQ / 游戏账号");
    m_tclsUser->setStyleSheet("QLineEdit{background:#171d24;border:1px solid #2a323b;"
                              "border-radius:6px;padding:8px;}");
    uRow->addWidget(m_tclsUser, 1);
    tl->addLayout(uRow);

    auto *pRow = new QHBoxLayout;
    pRow->addWidget(new QLabel("密码："));
    m_tclsPass = new QLineEdit;
    m_tclsPass->setEchoMode(QLineEdit::Password);
    m_tclsPass->setPlaceholderText("登录密码");
    m_tclsPass->setStyleSheet("QLineEdit{background:#171d24;border:1px solid #2a323b;"
                              "border-radius:6px;padding:8px;}");
    pRow->addWidget(m_tclsPass, 1);
    tl->addLayout(pRow);

    auto *rRow = new QHBoxLayout;
    rRow->addWidget(new QLabel("大区："));
    m_tclsRegion = new QComboBox;
    m_tclsRegion->addItems({"艾欧尼亚", "黑色玫瑰", "班德尔城", "皮尔特沃夫", "比尔吉沃特",
                            "诺克萨斯", "弗雷尔卓德", "德玛西亚", "祖安", "皮城警备",
                            "裁决之地", "扭曲丛林", "巨龙之巢", "影流", "守望之海",
                            "卡拉曼达", "皮尔特沃夫峡谷", "峡谷之巅"});
    m_tclsRegion->setCursor(Qt::PointingHandCursor);
    m_tclsRegion->setStyleSheet("QComboBox{background:#171d24;border:1px solid #2a323b;"
                                "border-radius:6px;padding:8px;}");
    rRow->addWidget(m_tclsRegion, 1);
    tl->addLayout(rRow);

    auto *loginBtn = new QPushButton("自动登录");
    loginBtn->setCursor(Qt::PointingHandCursor);
    tl->addWidget(loginBtn, 0, Qt::AlignRight);
    connect(loginBtn, &QPushButton::clicked, this, &LeagueTab::startTclsLogin);

    m_tclsStatus = new QLabel("将在游戏客户端启动后，自动定位 TCLS 登录窗口并通过系统辅助接口填写账号密码。");
    m_tclsStatus->setWordWrap(true);
    m_tclsStatus->setStyleSheet("color:#8b95a1;");
    tl->addWidget(m_tclsStatus);
    col->addWidget(tcls);

    return page;
}

// 实时数据页：排位段位 / 当前对局会话 / 近期战绩，全部走 LCU 本地 API
QWidget *LeagueTab::buildLivePage()
{
    auto *page = new QWidget;
    auto *col = new QVBoxLayout(page);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    const QString labelStyle =
        "background:#10151a;border:1px solid #2a323b;border-radius:6px;"
        "padding:10px;color:#dfe6ee;font-size:13px;";

    // 排位段位
    auto *rankBox = new QGroupBox("排位段位");
    auto *rankLay = new QVBoxLayout(rankBox);
    m_rankLabel = new QLabel("点击「获取排位信息」读取当前段位。");
    m_rankLabel->setWordWrap(true);
    m_rankLabel->setStyleSheet(labelStyle);
    rankLay->addWidget(m_rankLabel);
    auto *rankBtn = new QPushButton("获取排位信息");
    rankBtn->setCursor(Qt::PointingHandCursor);
    rankLay->addWidget(rankBtn, 0, Qt::AlignRight);
    connect(rankBtn, &QPushButton::clicked, this, &LeagueTab::refreshRanked);
    col->addWidget(rankBox);

    // 当前对局会话
    auto *sessionBox = new QGroupBox("当前对局会话");
    auto *sessionLay = new QVBoxLayout(sessionBox);
    m_sessionLabel = new QLabel("未在选人或对局中，或尚未获取。");
    m_sessionLabel->setWordWrap(true);
    m_sessionLabel->setStyleSheet(labelStyle);
    sessionLay->addWidget(m_sessionLabel);
    auto *sessionBtn = new QPushButton("获取当前对局");
    sessionBtn->setCursor(Qt::PointingHandCursor);
    sessionLay->addWidget(sessionBtn, 0, Qt::AlignRight);
    connect(sessionBtn, &QPushButton::clicked, this, &LeagueTab::refreshSession);
    col->addWidget(sessionBox);

    // 近期战绩
    auto *histBox = new QGroupBox("近期战绩");
    auto *histLay = new QVBoxLayout(histBox);
    m_historyLabel = new QLabel("点击「获取近期战绩」查看最近对局结果。");
    m_historyLabel->setWordWrap(true);
    m_historyLabel->setStyleSheet(labelStyle);
    histLay->addWidget(m_historyLabel, 1);
    auto *histBtn = new QPushButton("获取近期战绩");
    histBtn->setCursor(Qt::PointingHandCursor);
    histLay->addWidget(histBtn, 0, Qt::AlignRight);
    connect(histBtn, &QPushButton::clicked, this, &LeagueTab::refreshHistory);
    auto *detailRow = new QHBoxLayout;
    auto *detailBtn = new QPushButton("展开最近一场详情");
    detailBtn->setCursor(Qt::PointingHandCursor);
    detailRow->addStretch(1);
    detailRow->addWidget(detailBtn);
    histLay->addLayout(detailRow);
    connect(detailBtn, &QPushButton::clicked, this, &LeagueTab::refreshMatchDetail);
    col->addWidget(histBox, 1);

    // 云端战绩（SGP：跨大区网页战绩）
    auto *cloudBox = new QGroupBox("云端战绩（SGP）");
    auto *cloudLay = new QVBoxLayout(cloudBox);
    m_cloudLabel = new QLabel("点击「获取云端战绩」从 SGP 服务器拉取对战记录（需已登录）。");
    m_cloudLabel->setWordWrap(true);
    m_cloudLabel->setStyleSheet(labelStyle);
    cloudLay->addWidget(m_cloudLabel, 1);
    auto *cloudBtn = new QPushButton("获取云端战绩");
    cloudBtn->setCursor(Qt::PointingHandCursor);
    cloudLay->addWidget(cloudBtn, 0, Qt::AlignRight);
    connect(cloudBtn, &QPushButton::clicked, this, &LeagueTab::refreshCloudHistory);
    col->addWidget(cloudBox, 1);

    // 好友列表
    auto *friendBox = new QGroupBox("好友列表");
    auto *friendLay = new QVBoxLayout(friendBox);
    m_friendsLabel = new QLabel("点击「获取好友列表」查看在线好友。");
    m_friendsLabel->setWordWrap(true);
    m_friendsLabel->setStyleSheet(labelStyle);
    friendLay->addWidget(m_friendsLabel, 1);
    auto *friendBtn = new QPushButton("获取好友列表");
    friendBtn->setCursor(Qt::PointingHandCursor);
    friendLay->addWidget(friendBtn, 0, Qt::AlignRight);
    connect(friendBtn, &QPushButton::clicked, this, &LeagueTab::refreshFriends);
    col->addWidget(friendBox, 1);

    // 聊天会话
    auto *chatBox = new QGroupBox("聊天会话");
    auto *chatLay = new QVBoxLayout(chatBox);
    m_chatsLabel = new QLabel("点击「获取会话列表」查看与好友/队友的聊天。");
    m_chatsLabel->setWordWrap(true);
    m_chatsLabel->setStyleSheet(labelStyle);
    chatLay->addWidget(m_chatsLabel, 1);
    auto *chatBtn = new QPushButton("获取会话列表");
    chatBtn->setCursor(Qt::PointingHandCursor);
    chatLay->addWidget(chatBtn, 0, Qt::AlignRight);
    connect(chatBtn, &QPushButton::clicked, this, &LeagueTab::refreshChats);
    col->addWidget(chatBox, 1);

    return page;
}

// 好友列表：/lol-chat/v1/friends
void LeagueTab::refreshFriends()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        m_friendsLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-chat/v1/friends");
    fetch("/lol-chat/v1/friends", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonArray arr = doc.array();
        if (arr.isEmpty()) {
            m_friendsLabel->setText("好友列表为空。");
            return;
        }
        // 在线状态代码 -> 中文
        static const QHash<QString, QString> st = {
            {"offline", "离线"}, {"chat", "在线"}, {"away", "离开"},
            {"mobile", "移动端"}, {"dnd", "免打扰"}, {"spectating", "观战中"},
            {"inQueue", "对局中"}, {"inGame", "游戏中"}};
        QStringList lines;
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            QString name = o.value("gameName").toString();
            const QString tag = o.value("gameTag").toString();
            if (name.isEmpty())
                name = o.value("name").toString();
            if (name.isEmpty())
                continue;
            const QString avail = o.value("availability").toString();
            const QString note = o.value("note").toString();
            const int lpStatus = o.value("availability").toInt(-1);
            QString line = name;
            if (!tag.isEmpty())
                line += " #" + tag;
            if (!avail.isEmpty())
                line += QString("  [%1]").arg(st.value(avail, avail));
            else if (lpStatus >= 0)
                line += QString("  [%1]").arg(lpStatus == 0 ? "离线" : "在线");
            if (!note.isEmpty())
                line += "  " + note;
            lines << line;
        }
        m_friendsLabel->setText(lines.join("\n"));
    });
}

// 对局 & 大厅页：大厅/排队状态、选人阶段、自动接受、对局内实时数据
QWidget *LeagueTab::buildMatchPage()
{
    auto *page = new QWidget;
    auto *col = new QVBoxLayout(page);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    const QString labelStyle =
        "background:#10151a;border:1px solid #2a323b;border-radius:6px;"
        "padding:10px;color:#dfe6ee;font-size:13px;";

    // 大厅 / 排队状态
    auto *lobbyBox = new QGroupBox("大厅 / 排队状态");
    auto *lobbyLay = new QVBoxLayout(lobbyBox);
    m_lobbyLabel = new QLabel("点击「获取大厅状态」查看当前队列与组队。");
    m_lobbyLabel->setWordWrap(true);
    m_lobbyLabel->setStyleSheet(labelStyle);
    lobbyLay->addWidget(m_lobbyLabel);
    auto *lobbyBtn = new QPushButton("获取大厅状态");
    lobbyBtn->setCursor(Qt::PointingHandCursor);
    lobbyLay->addWidget(lobbyBtn, 0, Qt::AlignRight);
    connect(lobbyBtn, &QPushButton::clicked, this, &LeagueTab::refreshLobby);
    col->addWidget(lobbyBox);

    // 选人阶段
    auto *csBox = new QGroupBox("选人阶段");
    auto *csLay = new QVBoxLayout(csBox);
    m_champSelectLabel = new QLabel("点击「获取选人信息」查看当前选人阶段我方/敌方。");
    m_champSelectLabel->setWordWrap(true);
    m_champSelectLabel->setStyleSheet(labelStyle);
    csLay->addWidget(m_champSelectLabel);
    auto *csBtn = new QPushButton("获取选人信息");
    csBtn->setCursor(Qt::PointingHandCursor);
    csLay->addWidget(csBtn, 0, Qt::AlignRight);
    connect(csBtn, &QPushButton::clicked, this, &LeagueTab::refreshChampSelect);
    col->addWidget(csBox, 1);

    // 自动接受对局
    auto *rcBox = new QGroupBox("自动接受对局");
    auto *rcLay = new QHBoxLayout(rcBox);
    m_autoAccept = new QCheckBox("匹配成功后自动接受对局（每 2 秒检测一次 ready-check）");
    rcLay->addWidget(m_autoAccept, 1);
    auto *acceptNowBtn = new QPushButton("立即接受");
    acceptNowBtn->setCursor(Qt::PointingHandCursor);
    rcLay->addWidget(acceptNowBtn);
    col->addWidget(rcBox);
    connect(acceptNowBtn, &QPushButton::clicked, this, &LeagueTab::acceptReadyCheck);

    // 排队控制
    auto *qBox = new QGroupBox("排队控制");
    auto *qLay = new QVBoxLayout(qBox);
    auto *qRow = new QHBoxLayout;
    qRow->addWidget(new QLabel("队列："));
    m_queueCb = new QComboBox;
    m_queueCb->addItem("单双排 (420)", 420);
    m_queueCb->addItem("灵活组排 (440)", 440);
    m_queueCb->addItem("匹配 (430)", 430);
    m_queueCb->addItem("大乱斗 (450)", 450);
    m_queueCb->addItem("无限火力 (900)", 900);
    qRow->addWidget(m_queueCb, 1);
    auto *createBtn = new QPushButton("创建大厅");
    createBtn->setCursor(Qt::PointingHandCursor);
    qRow->addWidget(createBtn);
    qLay->addLayout(qRow);
    auto *qBtnRow = new QHBoxLayout;
    auto *startBtn = new QPushButton("开始排队");
    auto *stopBtn = new QPushButton("取消排队");
    startBtn->setCursor(Qt::PointingHandCursor);
    stopBtn->setCursor(Qt::PointingHandCursor);
    qBtnRow->addWidget(startBtn);
    qBtnRow->addWidget(stopBtn);
    qBtnRow->addStretch(1);
    qLay->addLayout(qBtnRow);
    col->addWidget(qBox);
    connect(createBtn, &QPushButton::clicked, this, &LeagueTab::createLobby);
    connect(startBtn, &QPushButton::clicked, this, &LeagueTab::startQueue);
    connect(stopBtn, &QPushButton::clicked, this, &LeagueTab::stopQueue);

    // 对局内实时数据（Live Client API，端口 2999）
    auto *liveBox = new QGroupBox("对局内实时数据（Live Client API）");
    auto *liveLay = new QVBoxLayout(liveBox);
    m_liveLabel = new QLabel("仅在对局进行中可用：读取 127.0.0.1:2999 的实时对局数据。");
    m_liveLabel->setWordWrap(true);
    m_liveLabel->setStyleSheet(labelStyle);
    liveLay->addWidget(m_liveLabel, 1);
    auto *liveBtn = new QPushButton("获取实时对局数据");
    liveBtn->setCursor(Qt::PointingHandCursor);
    liveLay->addWidget(liveBtn, 0, Qt::AlignRight);
    connect(liveBtn, &QPushButton::clicked, this, &LeagueTab::refreshLiveApi);
    col->addWidget(liveBox, 1);

    // 自动接受定时器
    connect(&m_readyTimer, &QTimer::timeout, this, &LeagueTab::onReadyTick);
    m_readyTimer.setInterval(2000);
    connect(m_autoAccept, &QCheckBox::toggled, this,
            [this](bool on) {
        if (on) m_readyTimer.start();
        else m_readyTimer.stop();
        if (on && !m_lockHost.isEmpty())
            m_clientLog->append("已开启自动接受对局。");
    });

    return page;
}

// 大厅 / 排队状态：/lol-lobby/v2/lobby
void LeagueTab::refreshLobby()
{
    if (m_lockHost.isEmpty()) {
        m_lobbyLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-lobby/v2/lobby");
    fetch("/lol-lobby/v2/lobby", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonObject o = doc.object();
        if (o.isEmpty()) {
            m_lobbyLabel->setText("当前不在任何大厅中。");
            return;
        }
        const QJsonObject cfg = o.value("gameConfig").toObject();
        const int queueId = cfg.value("id").toInt();
        const QString mode = cfg.value("gameMode").toString();
        const QJsonArray members = o.value("members").toArray();
        QStringList names;
        for (const QJsonValue &v : members) {
            const QString n = v.toObject().value("summonerName").toString();
            if (!n.isEmpty())
                names << n;
        }
        m_lobbyLabel->setText(QString("队列ID：%1 · 模式：%2\n组队成员：%3")
                                  .arg(queueId).arg(mode)
                                  .arg(names.isEmpty() ? "（无）" : names.join("、")));
    });
}

// 选人阶段：/lol-champ-select/v1/session
void LeagueTab::refreshChampSelect()
{
    if (m_lockHost.isEmpty()) {
        m_champSelectLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-champ-select/v1/session");
    fetch("/lol-champ-select/v1/session", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonObject o = doc.object();
        if (o.isEmpty()) {
            m_champSelectLabel->setText("当前不在选人阶段。");
            return;
        }
        const QStringList teamLabels = {"我方", "敌方"};
        const QJsonArray teams[] = {o.value("myTeam").toArray(),
                                    o.value("theirTeam").toArray()};
        QString text;
        for (int t = 0; t < 2; ++t) {
            text += QString("----- %1 -----\n").arg(teamLabels[t]);
            const QJsonArray &arr = teams[t];
            if (arr.isEmpty()) {
                text += "（无数据）\n";
                continue;
            }
            for (const QJsonValue &v : arr) {
                const QJsonObject p = v.toObject();
                const QString name = p.value("summonerName").toString();
                const int champ = p.value("championId").toInt();
                const int cell = p.value("cellId").toInt();
                text += QString("  位置%1  %2   [英雄%3]%4\n")
                        .arg(cell).arg(name.isEmpty() ? "?" : name)
                        .arg(champ).arg(champ > 0 ? "" : "（未选）");
            }
        }
        m_champSelectLabel->setText(text);
    });
}

// 立即接受对局
void LeagueTab::acceptReadyCheck()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ POST /lol-matchmaking/v1/ready-check/accept");
    postLcu("/lol-matchmaking/v1/ready-check/accept", [this](const QJsonDocument &) {
        m_clientLog->append("已发送接受对局请求。");
    });
}

// 自动接受的定时器轮询：检测到 InProgress 就点接受
void LeagueTab::onReadyTick()
{
    if (m_lockHost.isEmpty())
        return;
    fetch("/lol-matchmaking/v1/ready-check", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QString state = doc.object().value("state").toString();
        if (state == "InProgress" || state == "Searching")
            acceptReadyCheck();
    });
}

// 开始排队
void LeagueTab::startQueue()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ POST /lol-lobby/v2/lobby/matchmaking-search");
    postLcu("/lol-lobby/v2/lobby/matchmaking-search",
            [this](const QJsonDocument &) {
        m_clientLog->append("已发出开始排队请求。");
        refreshLobby();
    });
}

// 取消排队
void LeagueTab::stopQueue()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ DELETE /lol-lobby/v2/lobby/matchmaking-search");
    deleteLcu("/lol-lobby/v2/lobby/matchmaking-search",
              [this](const QJsonDocument &) {
        m_clientLog->append("已发出取消排队请求。");
        refreshLobby();
    });
}

// 聊天会话：/lol-chat/v1/conversations
void LeagueTab::refreshChats()
{
    if (m_lockHost.isEmpty()) {
        m_chatsLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-chat/v1/conversations");
    fetch("/lol-chat/v1/conversations", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonArray arr = doc.array();
        if (arr.isEmpty()) {
            m_chatsLabel->setText("暂无会话。");
            return;
        }
        QStringList lines;
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            const QString type = o.value("type").toString();
            const QJsonArray parts = o.value("participants").toArray();
            QString who;
            for (const QJsonValue &p : parts) {
                const QJsonObject po = p.toObject();
                const QString gn = po.value("gameName").toString();
                const QString tag = po.value("gameTag").toString();
                QString nn = po.value("name").toString();
                if (gn.isEmpty() && nn.isEmpty())
                    continue;
                if (gn.isEmpty())
                    nn = gn;
                if (tag.isEmpty())
                    who += (who.isEmpty() ? "" : "、") + gn;
                else
                    who += (who.isEmpty() ? "" : "、") + gn + "#" + tag;
            }
            const QString last = o.value("lastMessage").toObject()
                                     .value("body").toString();
            const int unread = o.value("unreadMessageCount").toInt(0);
            QString line;
            if (!who.isEmpty())
                line += who;
            else
                line += "(" + type + ")";
            if (unread > 0)
                line += QString("  [未读%1]").arg(unread);
            if (!last.isEmpty())
                line += "：\n   " + last;
            lines << line;
        }
        m_chatsLabel->setText(lines.join("\n\n"));
    });
}

// 单场战绩详情：/lol-match-history/v1/products/lol/{puuid}/matches/{gameId}
void LeagueTab::refreshMatchDetail()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        return;
    }
    if (m_puuid.isEmpty() || m_lastGameId <= 0) {
        m_historyLabel->setText("无最近一场可展开，请先获取近期战绩。");
        return;
    }
    m_clientLog->append("→ GET match detail " + QString::number(m_lastGameId));
    const QString path = "/lol-match-history/v1/products/lol/" + m_puuid
                         + "/matches/" + QString::number(m_lastGameId);
    fetch(path, m_lockAuth, [this](const QJsonDocument &doc) {
        const QJsonObject o = doc.object();
        const QJsonArray parts = o.value("participants").toArray();
        const QJsonArray identities = o.value("participantIdentities").toArray();
        int idx = -1;
        for (int j = 0; j < identities.size(); ++j) {
            const QJsonObject player = identities[j].toObject()
                    .value("player").toObject();
            if (jsonStr(player, "summonerId") == m_summonerId) { idx = j; break; }
        }
        if (idx < 0 || idx >= parts.size()) {
            m_historyLabel->setText("对局详情中未找到本召唤师。");
            return;
        }
        const QJsonObject p = parts[idx].toObject();
        const QJsonObject st = p.value("stats").toObject();
        const bool win = st.value("win").toBool();
        const int champ = p.value("championId").toInt();
        const int lvl = st.value("champLevel").toInt();
        // 装备：item0..item6
        QStringList items;
        for (int it = 0; it <= 6; ++it) {
            const int id = st.value(QString("item%1").arg(it)).toInt();
            if (id > 0) items << QString::number(id);
        }
        const QString itemStr = items.isEmpty() ? "（无装备数据）" : items.join(", ");
        const int gold = st.value("goldEarned").toInt();
        const int cs = st.value("totalMinionsKilled").toInt()
                       + st.value("neutralMinionsKilled").toInt();
        const qint64 dmg = st.value("totalDamageDealtToChampions")
                               .toVariant().toLongLong();
        const qint64 tank = st.value("totalDamageTaken").toVariant().toLongLong();
        const int vision = st.value("visionScore").toInt();
        const int wards = st.value("visionWardsBoughtInGame").toInt();
        QString text = QString("最近一场：%1 · 英雄%2 · %3级\n")
                           .arg(win ? "胜利 ✔" : "失败 ✘").arg(champ).arg(lvl);
        text += QString("经济：%1 G · 补刀：%2\n").arg(gold).arg(cs);
        text += QString("伤害：%1 · 承伤：%2\n").arg(dmg).arg(tank);
        text += QString("视野分：%1 · 买眼：%2\n").arg(vision).arg(wards);
        text += QString("装备ID：%1").arg(itemStr);
        m_historyLabel->setText(text);
    });
}

// 云端战绩：SGP 服务器（Bearer 鉴权 + 受信任 HTTPS 地址）
void LeagueTab::refreshCloudHistory()
{
    if (m_lockHost.isEmpty()) {
        m_cloudLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    if (m_puuid.isEmpty()) {
        m_cloudLabel->setText("缺少玩家标识，请先在「客户端交互」页获取召唤师信息。");
        return;
    }
    m_clientLog->append("→ SGP：获取平台标识 /lol-chat/v1/me");
    // ① 平台标识
    fetch("/lol-chat/v1/me", m_lockAuth, [this](const QJsonDocument &me) {
        QString platform = me.object().value("platformId").toString();
        if (platform.isEmpty()) {
            m_clientLog->append("→ SGP：回退读取平台配置");
            fetch("/lol-platform-config/v1/namespaces/LoginDataPacket/platformId",
                  m_lockAuth, [this](const QJsonDocument &p) {
                const QString plt = p.object().isEmpty()
                        ? p.array().isEmpty()
                              ? QString() : p.array().first().toString()
                        : p.object().begin().value().toString();
                cloudHistoryAuth(plt.isEmpty() ? "HN1" : plt);
            });
            return;
        }
        cloudHistoryAuth(platform);
    });
}

// ② SGP 鉴权并通过 Bearer 取战绩
void LeagueTab::cloudHistoryAuth(const QString &platform)
{
    // 仅支持已验证的腾讯服地址，与 .NET 一致：不自行拼装 host
    const QString plat = platform.toUpper();
    QString host;
    if (plat == "HN1") host = "https://hn1-k8s-sgp.lol.qq.com:21019";
    else if (plat == "HN10") host = "https://hn10-k8s-sgp.lol.qq.com:21019";
    else if (plat == "CQ100") host = "https://cq100-sgp.lol.qq.com:21019";
    else {
        m_clientLog->append(QString("SGP：大区 %1 暂无已验证地址").arg(platform));
        m_cloudLabel->setText(QString("大区 %1 尚无已验证的 SGP 地址。").arg(platform));
        return;
    }
    m_clientLog->append("→ SGP：获取登录凭据 /entitlements/v1/token");
    fetch("/entitlements/v1/token", m_lockAuth, [this, host](const QJsonDocument &tok) {
        const QString bearer = tok.object().value("accessToken").toString();
        if (bearer.isEmpty()) {
            m_cloudLabel->setText("无法取得 SGP 登录凭据，请确认已登录。");
            return;
        }
        const QString path = "/match-history-query/v1/products/lol/player/"
                             + QString::fromLatin1(QUrl::toPercentEncoding(m_puuid))
                             + "/SUMMARY?startIndex=0&count=6";
        m_clientLog->append("→ SGP SUMMARY " + host);
        fetchBearer(QUrl(host + path), bearer, [this](const QJsonDocument &doc) {
            const QJsonArray rows = doc.object().value("games").toArray();
            if (rows.isEmpty()) {
                m_cloudLabel->setText("云端暂无对局记录。");
                return;
            }
            QStringList lines;
            for (const QJsonValue &rowV : rows) {
                const QJsonObject row = rowV.toObject();
                // 仅有 metadata 的空索引行跳过
                const QJsonValue jsonVal = row.value("json");
                if (jsonVal.isNull() || jsonVal.isUndefined())
                    continue;
                const QJsonObject g = jsonVal.toObject();
                const QString mode = g.value("gameMode").toString();
                const qint64 creation = g.value("gameCreation").toVariant().toLongLong();
                const QString timeStr = QDateTime::fromMSecsSinceEpoch(creation)
                        .toString("yyyy-MM-dd HH:mm");
                lines << QString("◆ %1  %2").arg(timeStr).arg(modeName(mode));

                const QJsonArray identities = g.value("participantIdentities").toArray();
                const QJsonArray parts = g.value("participants").toArray();
                int idx = -1;
                for (int j = 0; j < identities.size(); ++j) {
                    const QJsonObject player = identities[j].toObject()
                            .value("player").toObject();
                    if (jsonStr(player, "summonerId") == m_summonerId
                        || jsonStr(player, "puuid") == m_puuid) { idx = j; break; }
                }
                if (idx >= 0 && idx < parts.size()) {
                    const QJsonObject p = parts[idx].toObject();
                    const QJsonObject st = p.value("stats").toObject();
                    const int k = st.value("kills").toInt();
                    const int d = st.value("deaths").toInt();
                    const int a = st.value("assists").toInt();
                    const bool win = st.value("win").toBool();
                    lines << QString("    %1  玩家%2   %3/%4/%5")
                                .arg(win ? "胜利 ✔" : "失败 ✘")
                                .arg(p.value("championId").toInt())
                                .arg(k).arg(d).arg(a);
                } else {
                    lines << "    （对局中无本玩家记录）";
                }
            }
            m_cloudLabel->setText(lines.join("\n"));
        });
    });
}

// 向任意受信任 URL 发带 Bearer 的 GET（SGP 用）
void LeagueTab::fetchBearer(const QUrl &url, const QString &bearer,
                            const std::function<void(const QJsonDocument &)> &cb)
{
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());
    req.setRawHeader("Accept", "application/json");
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(conf);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::sslErrors, this,
            [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_clientLog->append("SGP 请求失败：" + reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(reply->readAll()));
    });
}

// 创建指定队列大厅
void LeagueTab::createLobby()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        return;
    }
    const int queueId = m_queueCb ? m_queueCb->currentData().toInt() : 430;
    m_clientLog->append(QString("→ POST /lol-lobby/v2/lobby  queueId=%1").arg(queueId));
    QJsonObject body;
    body.insert("queueId", queueId);
    body.insert("isCustom", false);
    postLcuBody("/lol-lobby/v2/lobby", body,
                [this](const QJsonDocument &) {
        m_clientLog->append("大厅已创建，可点击「开始排队」。");
        refreshLobby();
    });
}

// 对局内实时数据：Live Client API（127.0.0.1:2999，无需鉴权）
void LeagueTab::refreshLiveApi()
{
    m_clientLog->append("→ GET https://127.0.0.1:2999/liveclientdata/allgamedata");
    fetchLive("/liveclientdata/allgamedata", [this](const QJsonDocument &doc) {
        const QJsonObject o = doc.object();
        if (o.isEmpty()) {
            m_liveLabel->setText("未获取到实时对局数据（请确认对局已开始且端口 2999 已开放）。");
            return;
        }
        const QJsonArray all = o.value("allPlayers").toArray();
        QStringList blue, red;
        for (const QJsonValue &v : all) {
            const QJsonObject p = v.toObject();
            const QString name = p.value("summonerName").toString();
            const QString champ = p.value("championName").toString();
            const QJsonObject st = p.value("scores").toObject();
            const int k = st.value("kills").toInt();
            const int d = st.value("deaths").toInt();
            const int a = st.value("assists").toInt();
            const int lvl = p.value("level").toInt();
            const int cs = st.value("creepScore").toInt();
            const QString line = QString("  %1(%2)  %3级  %4/%5/%6  CS%7")
                    .arg(name).arg(champ).arg(lvl).arg(k).arg(d).arg(a).arg(cs);
            const QString team = p.value("team").toString();
            if (team == "ORDER") blue << line;
            else if (team == "CHAOS") red << line;
        }
        QString text = "----- 蓝方（ORDER） -----\n";
        text += blue.isEmpty() ? "（无数据）\n" : blue.join("\n") + "\n";
        text += "----- 红方（CHAOS） -----\n";
        text += red.isEmpty() ? "（无数据）" : red.join("\n");
        m_liveLabel->setText(text);
    });
}

// 排位段位：/lol-ranked/v1/current-ranked-stats
void LeagueTab::refreshRanked()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        m_rankLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-ranked/v1/current-ranked-stats");
    fetch("/lol-ranked/v1/current-ranked-stats", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonArray arr = doc.array();
        if (arr.isEmpty()) {
            m_rankLabel->setText("暂未获得排位数据（可能未打定级或接口返回空）。");
            return;
        }
        // 段位等第 -> 名称（LCU 以整数层级表达）
        static const QStringList tierNames = {
            "坚韧黑铁", "英勇黄铜", "不屈白银", "荣耀黄金", "璀璨钻石",
            "超凡大师", "傲世宗师", "最强王者"};
        QStringList lines;
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            const QString queue = o.value("queueType").toString();
            if (queue != "RANKED_SOLO_5x5" && queue != "RANKED_FLEX_SR")
                continue;
            const int tier = o.value("rankedTier").toInt();
            const int division = o.value("rankedDivision").toInt() + 1;
            const QString tierName = tier >= 0 && tier < tierNames.size()
                    ? tierNames[tier] : QString("层级%1").arg(tier);
            QString div = division >= 1 && division <= 4
                    ? QString("%1").arg(division) : "—";
            const int lp = o.value("leaguePoints").toInt();
            const int wins = o.value("wins").toInt();
            const int losses = o.value("losses").toInt();
            lines << QString("%1  %2段%3  %4胜点  胜%5/负%6")
                        .arg(queue == "RANKED_FLEX_SR" ? "灵活排位" : "单双排")
                        .arg(tierName).arg(div).arg(lp).arg(wins).arg(losses);
        }
        m_rankLabel->setText(lines.isEmpty() ? "暂无排位赛数据。" : lines.join("\n"));
    });
}

// 当前对局会话：阶段 + 对局详情
void LeagueTab::refreshSession()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        m_sessionLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-gameflow/v1/gameflow-phase");
    fetch("/lol-gameflow/v1/gameflow-phase", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QString phase = doc.toVariant().toString();
        if (phase != "ChampSelect" && phase != "GameStart"
            && phase != "InProgress" && phase != "WaitingForStats") {
            m_sessionLabel->setText(QString("当前处于大厅（阶段：%1），未在对局中。")
                                        .arg(phase));
            return;
        }
        m_clientLog->append("→ GET /lol-gameflow/v1/session");
        fetch("/lol-gameflow/v1/session", m_lockAuth,
              [this, phase](const QJsonDocument &doc) {
            const QJsonObject session = doc.object();
            const QString mode = session.value("gameData")
                    .toObject().value("gameMode").toString();
            const QJsonArray players = session.value("gameData")
                    .toObject().value("players").toArray();
            QStringList blue, red;
            for (const QJsonValue &v : players) {
                const QJsonObject p = v.toObject();
                const QString name = p.value("summonerName").toString();
                if (name.isEmpty())
                    continue;
                const QString champ = QString::number(p.value("championId").toInt());
                const int team = p.value("team").toInt();
                const QString pos = p.value("position").toString();
                const QString line = QString("%1  [英雄%2 · %3]")
                        .arg(name).arg(champ).arg(pos);
                if (team == 100) blue << line;
                else if (team == 200) red << line;
            }
            QString text = QString("阶段：%1 · 模式：%2\n").arg(phase).arg(mode);
            text += "----- 蓝方（我方/100） -----\n";
            text += blue.isEmpty() ? "（无数据）\n" : blue.join("\n") + "\n";
            text += "----- 红方（200） -----\n";
            text += red.isEmpty() ? "（无数据）" : red.join("\n");
            m_sessionLabel->setText(text);
        });
    });
}

// 近期战绩：/lol-match-history/v1/products/lol/{puuid}/matches
void LeagueTab::refreshHistory()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        m_historyLabel->setText("尚未连接到客户端，请先连接。");
        return;
    }
    if (m_summonerId.isEmpty()) {
        m_historyLabel->setText("缺少 summonerId，请先在「客户端交互」页获取召唤师信息。");
        return;
    }
    m_clientLog->append("→ GET /lol-match-history/v1/products/lol/.../matches");
    fetch("/lol-match-history/v1/products/lol/"+m_puuid+"/matches", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonObject games = doc.object().value("games").toObject();
        const QJsonArray list = games.value("games").toArray();
        if (list.isEmpty()) {
            m_historyLabel->setText("暂无对局记录。");
            return;
        }
        QStringList lines;
        const int n = qMin(list.size(), 8);
        for (int i = 0; i < n; ++i) {
            const QJsonObject g = list[i].toObject();
            if (i == 0)
                m_lastGameId = g.value("gameId").toVariant().toLongLong();
            const QString mode = g.value("gameMode").toString();
            const qint64 creation = g.value("gameCreation").toVariant().toLongLong();
            const QString timeStr = QDateTime::fromMSecsSinceEpoch(creation)
                    .toString("yyyy-MM-dd HH:mm");
            lines << QString("%1  %2").arg(timeStr).arg(modeName(mode));

            // 在 participantIdentities 中找本召唤师的下标
            const QJsonArray identities = g.value("participantIdentities").toArray();
            const QJsonArray parts = g.value("participants").toArray();
            int idx = -1;
            for (int j = 0; j < identities.size(); ++j) {
                const QJsonObject player = identities[j].toObject()
                        .value("player").toObject();
                const QString pid = jsonStr(player, "summonerId");
                if (pid == m_summonerId) { idx = j; break; }
            }
            if (idx >= 0 && idx < parts.size()) {
                const QJsonObject p = parts[idx].toObject();
                const QJsonObject st = p.value("stats").toObject();
                const int k = st.value("kills").toInt();
                const int d = st.value("deaths").toInt();
                const int a = st.value("assists").toInt();
                const bool win = st.value("win").toBool();
                const int champ = p.value("championId").toInt();
                lines << QString("    %1  英雄%2   %3/%4/%5")
                            .arg(win ? "胜利 ✔" : "失败 ✘")
                            .arg(champ).arg(k).arg(d).arg(a);
            } else {
                lines << "    （未找到本召唤师对局明细）";
            }
        }
        m_historyLabel->setText(lines.join("\n"));
    });
}

// 解析 lockfile 内容：name:pid:port:password:protocol
bool LeagueTab::parseLockfile(const QString &content, int *port, QString *password,
                              QString *protocol)
{
    const QStringList parts = content.trimmed().split(':');
    if (parts.size() < 5)
        return false;
    bool ok = false;
    const int p = parts[2].toInt(&ok);
    if (!ok || p <= 0)
        return false;
    if (port) *port = p;
    if (password) *password = parts[3];
    if (protocol) *protocol = parts[4];
    return true;
}

// 扫描常见安装路径查找 lockfile
bool LeagueTab::findLockfile(QString *path, int *port, QString *password, QString *protocol)
{
    QStringList basePaths;
    // 用户手动指定的路径
    if (m_lockPath && !m_lockPath->text().trimmed().isEmpty())
        basePaths << QFileInfo(m_lockPath->text().trimmed()).absolutePath();

    // 常见安装根目录
    basePaths
        << "C:/Riot Games/League of Legends"
        << "C:/Program Files/Riot Games/League of Legends"
        << "D:/Riot Games/League of Legends"
        << "D:/英雄联盟/League of Legends"
        << QDir(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)).absolutePath() + "/Riot Games/League of Legends";

    const QString exeDir = QCoreApplication::applicationDirPath();
    basePaths << exeDir;

    for (const QString &base : basePaths) {
        const QString lock = base + "/lockfile";
        QFile f(lock);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QString content = QString::fromUtf8(f.readAll().trimmed());
        f.close();
        if (parseLockfile(content, port, password, protocol)) {
            if (path) *path = lock;
            return true;
        }
    }
    return false;
}

// 连接客户端：找到 lockfile 即解析出端口/密钥，准备请求头
void LeagueTab::connectToClient()
{
    m_clientLog->append("== 尝试连接英雄联盟客户端 ==");

    // 若用户手动输入了文件路径，优先按其解析；失败再自动扫描
    if (m_lockPath && !m_lockPath->text().trimmed().isEmpty()) {
        QFile f(m_lockPath->text().trimmed());
        if (f.open(QIODevice::ReadOnly)) {
            const QString content = QString::fromUtf8(f.readAll().trimmed());
            f.close();
            int port = 0;
            QString password, protocol;
            if (parseLockfile(content, &port, &password, &protocol)) {
                onLockfileFound(m_lockPath->text(), port, password, protocol);
                return;
            }
        }
        m_clientLog->append("手动 lockfile 解析失败，改为自动扫描。");
        m_lockPath->clear();
    }

    QString lockPath, password, protocol;
    int port = 0;
    if (!findLockfile(&lockPath, &port, &password, &protocol)) {
        m_lockStatus->setText("未找到 lockfile，请确认已登录客户端并指定路径");
        m_clientLog->append("自动扫描未找到 lockfile。");
        return;
    }
    onLockfileFound(lockPath, port, password, protocol);
}

void LeagueTab::onLockfileFound(const QString &lockfilePath, int port,
                                const QString &password, const QString &protocol)
{
    m_lockHost = QString("https://127.0.0.1:%1").arg(port);
    m_lockProtocol = protocol;
    const QByteArray cred = QByteArray("riot:") + password.toUtf8();
    m_lockAuth = QString::fromLatin1(cred.toBase64());

    m_lockStatus->setText(QString("已连接本地客户端（端口 %1）").arg(port));
    m_lookupBtn->setEnabled(true);
    m_clientLog->append(QString("已解析 lockfile：%1").arg(lockfilePath));
    m_clientLog->append(QString("端口=%1 · 协议=%2 · 鉴权头=riot:****").arg(port).arg(protocol));
}

// 发起 HTTPS 请求：忽略证书、带 Basic 鉴权
void LeagueTab::fetch(const QString &apiPath, const QString &lockfileAuth,
                      const std::function<void(const QJsonDocument &)> &cb)
{
    Q_UNUSED(lockfileAuth);
    if (m_lockHost.isEmpty())
        return;
    const QUrl url(m_lockHost + apiPath);
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", "Basic " + m_lockAuth.toUtf8());
    req.setRawHeader("Accept", "application/json");

    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    if (s_ignoreCertErrors)
        conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(conf);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::sslErrors, this,
            [this, reply](const QList<QSslError> &) {
        if (s_ignoreCertErrors)
            reply->ignoreSslErrors();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_clientLog->append("请求失败：" + reply->errorString());
            return;
        }
        const QByteArray data = reply->readAll();
        m_clientLog->append("收到响应：" + QString::fromUtf8(data.left(200)));
        cb(QJsonDocument::fromJson(data));
    });
}

// 发起 LCU POST 请求（用于接受对局等动作）
void LeagueTab::postLcu(const QString &apiPath,
                        const std::function<void(const QJsonDocument &)> &cb)
{
    if (m_lockHost.isEmpty())
        return;
    QNetworkRequest req(QUrl(m_lockHost + apiPath));
    req.setRawHeader("Authorization", "Basic " + m_lockAuth.toUtf8());
    req.setRawHeader("Accept", "application/json");
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  QStringLiteral("application/json"));

    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(conf);

    QNetworkReply *reply = m_nam->post(req, QByteArray());
    connect(reply, &QNetworkReply::sslErrors, this,
            [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_clientLog->append("POST 失败：" + reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(reply->readAll()));
    });
}

// 发起带 JSON body 的 LCU POST 请求（创建大厅等）
void LeagueTab::postLcuBody(const QString &apiPath, const QJsonObject &body,
                            const std::function<void(const QJsonDocument &)> &cb)
{
    if (m_lockHost.isEmpty())
        return;
    QNetworkRequest req(QUrl(m_lockHost + apiPath));
    req.setRawHeader("Authorization", "Basic " + m_lockAuth.toUtf8());
    req.setRawHeader("Accept", "application/json");
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  QStringLiteral("application/json"));

    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(conf);

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = m_nam->post(req, payload);
    connect(reply, &QNetworkReply::sslErrors, this,
            [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_clientLog->append("POST 失败：" + reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(reply->readAll()));
    });
}

// 发起 LCU DELETE 请求（用于取消排队等动作）
void LeagueTab::deleteLcu(const QString &apiPath,
                          const std::function<void(const QJsonDocument &)> &cb)
{
    if (m_lockHost.isEmpty())
        return;
    QNetworkRequest req(QUrl(m_lockHost + apiPath));
    req.setRawHeader("Authorization", "Basic " + m_lockAuth.toUtf8());
    req.setRawHeader("Accept", "application/json");
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(conf);

    QNetworkReply *reply = m_nam->deleteResource(req);
    connect(reply, &QNetworkReply::sslErrors, this,
            [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_clientLog->append("DELETE 失败：" + reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(reply->readAll()));
    });
}

// 对局内实时数据请求：https://127.0.0.1:2999，无需鉴权，忽略自签证书
void LeagueTab::fetchLive(const QString &path,
                          const std::function<void(const QJsonDocument &)> &cb)
{
    QNetworkRequest req(QUrl(QString("https://127.0.0.1:2999") + path));
    req.setRawHeader("Accept", "application/json");
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setPeerVerifyMode(QSslSocket::VerifyNone);
    req.setSslConfiguration(conf);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::sslErrors, this,
            [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, cb]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_clientLog->append("实时数据请求失败：" + reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(reply->readAll()));
    });
}

// 获取当前登录召唤师信息
void LeagueTab::lookupSummoner()
{
    if (m_lockHost.isEmpty()) {
        m_clientLog->append("尚未连接到客户端，请先连接。");
        return;
    }
    m_clientLog->append("→ GET /lol-summoner/v1/current-summoner");
    fetch("/lol-summoner/v1/current-summoner", m_lockAuth,
          [this](const QJsonDocument &doc) {
        const QJsonObject o = doc.object();
        const QString name = o.value("displayName")
                .toVariant().isValid() ? o.value("displayName").toString()
                                       : o.value("summonerName").toString();
        const QString lvl = o.value("summonerLevel").toString();
        m_puuid = o.value("puuid").toString();
        m_summonerId = jsonStr(o, "summonerId");
        m_summonerName->setText(name.isEmpty() ? m_summonerId : name);
        m_summonerLevel->setText(lvl.isEmpty() ? jsonStr(o, "level") : lvl);
        const QString icon = jsonStr(o, "profileIconId");
        const QString aid = jsonStr(o, "accountId");
        QStringList det;
        if (!icon.isEmpty()) det << "头像ID=" + icon;
        if (!aid.isEmpty()) det << "账号ID=" + aid;
        if (!m_puuid.isEmpty()) det << "puuid=" + m_puuid;
        m_summonerDetail->setText(det.join(" · "));
        m_clientLog->append(QString("已记录 summonerId=%1 · puuid=%2")
                                .arg(m_summonerId, m_puuid));
    });
    // 获取 process control 等额外信息可选，此处保持精简
}

// ---------- 客户端启动 + TCLS 自动登录 + 换肤编排 ----------

// 镜像 GameClientExecutablePaths.FindDirectlyIn：在安装目录中直接查找支持的客户端入口。
QString LeagueTab::findClientExecutable(const QString &directory)
{
    const QString base = directory.trimmed();
    if (base.isEmpty()) return {};
    QString r;
    QFileInfo info(base);
    QFileInfo tcls(QDir(base).filePath(QStringLiteral("TCLS/client.exe")));
    if (tcls.exists()) return tcls.absoluteFilePath();
    if (info.fileName().compare("TCLS", Qt::CaseInsensitive) == 0) {
        QFileInfo client(QDir(base).filePath("client.exe"));
        if (client.exists()) return client.absoluteFilePath();
    }
    QFileInfo league(QDir(base).filePath("LeagueClient.exe"));
    return league.exists() ? league.absoluteFilePath() : r;
}

void LeagueTab::browseClientDir()
{
    const QString dir = QFileDialog::getExistingDirectory(this, "选择英雄联盟安装目录", m_clientDir->text());
    if (!dir.isEmpty()) m_clientDir->setText(dir);
}

void LeagueTab::launchClient()
{
    const QString dir = m_clientDir->text().trimmed();
    if (dir.isEmpty()) { m_clientLog->append("请先填写或浏览选择安装目录。"); return; }
    QString exe = findClientExecutable(dir);
    if (exe.isEmpty()) {
        m_clientLog->append("所选目录下未找到 TCLS\\client.exe 或 LeagueClient.exe。");
        return;
    }
    m_clientLog->append("→ " + exe);
    if (QProcess::startDetached(exe))
        m_clientLog->append(QString("已发起启动 %1。如为 TCLS 启动器，可随后执行「自动登录」。")
                                .arg(QFileInfo(exe).fileName()));
    else
        m_clientLog->append("启动失败，请检查权限或路径。");
}

#ifdef Q_OS_WIN
// 在独立线程（STA）中执行 UI 自动化，避免阻塞主线程；逐步进度经 append 回调回传。
static QString uiaTclsLogin(const QString &user, const QString &pass, const QString &region,
                            const std::function<void(const QString &)> &append)
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return "初始化 COM 失败。";
    IUIAutomation *au = nullptr;
    hr = CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                          IID_IUIAutomation, reinterpret_cast<void **>(&au));
    if (FAILED(hr) || !au) return "无法初始化 Windows UI 自动化。";

    const auto toBstr = [](const QString &s) -> BSTR {
        const std::wstring w = s.toStdWString();
        return SysAllocStringLen(w.c_str(), static_cast<UINT>(w.size()));
    };

    bool filled = false, regionDone = false, started = false;
    for (int attempt = 0; attempt < 40 && !started; ++attempt) {
        Sleep(300);

        IUIAutomationCondition *all = nullptr; au->CreateTrueCondition(&all);
        IUIAutomationElement *root = nullptr;  au->GetRootElement(&root);
        IUIAutomationElementArray *arr = nullptr; int len = 0;
        if (root) root->FindAll(TreeScope_Descendants, all, &arr);
        if (arr) arr->get_Length(&len);

        IUIAutomationElement *acct = nullptr, *pw = nullptr, *login = nullptr;
        IUIAutomationElement *combo = nullptr, *go = nullptr;
        for (LONG i = 0; i < len; ++i) {
            IUIAutomationElement *el = nullptr;
            if (FAILED(arr->GetElement(i, &el)) || !el) continue;
            CONTROLTYPEID ct = 0; el->get_CurrentControlType(&ct);
            BSTR bn = nullptr; el->get_CurrentName(&bn);
            std::wstring nm(bn && *bn ? bn : L"");
            if (ct == UIA_EditControlTypeId) {
                BOOL isPw = FALSE;
                VARIANT v; VariantInit(&v);
                if (SUCCEEDED(el->GetCurrentPropertyValue(UIA_IsPasswordPropertyId, &v)) && v.vt == VT_BOOL)
                    isPw = v.boolVal ? TRUE : FALSE;
                VariantClear(&v);
                if (isPw && !pw) { el->AddRef(); pw = el; }
                else if (!isPw && !acct) { el->AddRef(); acct = el; }
            } else if (ct == UIA_ButtonControlTypeId) {
                if (nm == L"登录" && !login) { el->AddRef(); login = el; }
                if (nm == L"进入游戏" && !go) { el->AddRef(); go = el; }
            } else if (ct == UIA_ComboBoxControlTypeId && !combo) {
                el->AddRef(); combo = el;
            }
            if (bn) SysFreeString(bn);
            el->Release();
        }
        if (arr) arr->Release();
        if (root) root->Release();
        if (all) all->Release();

        if (!filled && acct && pw && login) {
            IUIAutomationValuePattern *va = nullptr, *vp = nullptr;
            if (SUCCEEDED(acct->GetCurrentPatternAs(UIA_ValuePatternId,
                        IID_IUIAutomationValuePattern, (void **)&va)) && va) {
                BSTR b = toBstr(user); if (b) { va->SetValue(b); SysFreeString(b); }
            }
            if (SUCCEEDED(pw->GetCurrentPatternAs(UIA_ValuePatternId,
                        IID_IUIAutomationValuePattern, (void **)&vp)) && vp) {
                BSTR b = toBstr(pass); if (b) { vp->SetValue(b); SysFreeString(b); }
            }
            IUIAutomationInvokePattern *inv = nullptr;
            if (SUCCEEDED(login->GetCurrentPatternAs(UIA_InvokePatternId,
                        IID_IUIAutomationInvokePattern, (void **)&inv)) && inv)
                inv->Invoke();
            filled = true;
            append("已填写账号密码并提交登录请求。");
        }

        if (filled && !regionDone && combo) {
            IUIAutomationValuePattern *vc = nullptr;
            if (SUCCEEDED(combo->GetCurrentPatternAs(UIA_ValuePatternId,
                        IID_IUIAutomationValuePattern, (void **)&vc)) && vc) {
                BSTR b = toBstr(region);
                if (b) { vc->SetValue(b); SysFreeString(b); regionDone = true; }
            }
        }

        if (filled && go) {
            IUIAutomationInvokePattern *inv = nullptr;
            if (SUCCEEDED(go->GetCurrentPatternAs(UIA_InvokePatternId,
                        IID_IUIAutomationInvokePattern, (void **)&inv)) && inv) {
                inv->Invoke();
                started = true;
                append("已请求进入游戏。");
            }
        }

        if (acct) acct->Release();
        if (pw) pw->Release();
        if (login) login->Release();
        if (combo) combo->Release();
        if (go) go->Release();
    }
    au->Release();

    if (started) return "已请求进入游戏，等待客户端连接。";
    if (filled) return "已提交账号密码；若出现滑块/验证码或自绘登录表单，请在 TCLS 中手动完成。";
    return "未能识别到 TCLS 登录控件（可能为自绘表单），请手动登录。";
}
#else
static QString uiaTclsLogin(const QString &, const QString &, const QString &,
                            const std::function<void(const QString &)> &)
{ return "TCLS 自动登录仅支持 Windows。"; }
#endif

void LeagueTab::startTclsLogin()
{
    const QString user = m_tclsUser->text().trimmed();
    const QString pass = m_tclsPass->text();
    if (user.isEmpty() || pass.isEmpty()) {
        m_tclsStatus->setText("请先填写账号与密码。");
        return;
    }
    const QString region = m_tclsRegion->currentText();
    Q_UNUSED(user); Q_UNUSED(pass); Q_UNUSED(region);

    // 若已配置安装目录且启动器未在运行，则先拉起（TCLS 重复启动不会重复开实例）。
    const QString dir = m_clientDir->text().trimmed();
    if (!dir.isEmpty()) {
        const QString exe = findClientExecutable(dir);
        if (!exe.isEmpty()) QProcess::startDetached(exe);
    }

// 后台线程中执行 UI 自动化，避免阻塞主界面；进度与结果回主线程更新。
    m_clientLog->append("TCLS 自动登录：已在后台线程启动。");
    m_tclsStatus->setText("正在后台通过系统 UI 自动化定位 TCLS 登录窗口…");

    QThread *th = QThread::create([user, pass, region, this]() {
        const auto append = [this](const QString &s) {
            QMetaObject::invokeMethod(this, [this, s]() { m_clientLog->append(s); },
                                      Qt::QueuedConnection);
        };
        const QString done = uiaTclsLogin(user, pass, region, append);
        QMetaObject::invokeMethod(this, [this, done]() { m_tclsStatus->setText(done); },
                                  Qt::QueuedConnection);
    });
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    th->start();
}

// 换肤：外部宿主 league-skin-core-host.exe，使用同步进程调用读取 JSON 编排结果
QString LeagueTab::skinHost() const
{ return m_skinHostPath ? m_skinHostPath->text().trimmed() : QString(); }

void LeagueTab::browseSkinHost()
{
    const QString file = QFileDialog::getOpenFileName(this, "选择 league-skin-core-host.exe",
                                                      m_skinHostPath->text());
    if (!file.isEmpty()) m_skinHostPath->setText(file);
}

void LeagueTab::skinStatus()
{
    const QString host = skinHost();
    if (host.isEmpty()) { m_skinStatus->setText("请先选择换肤宿主 league-skin-core-host.exe。"); return; }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(host, {"status"});
    if (!p.waitForStarted(3000)) { m_skinStatus->setText("无法启动宿主：" + p.errorString()); return; }
    if (!p.waitForFinished(15000)) { p.kill(); m_skinStatus->setText("宿主执行超时。"); return; }
    m_skinCatalog->setPlainText(QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed());
    m_skinStatus->setText("状态已查询。");
}

void LeagueTab::skinCatalog()
{
    const QString host = skinHost();
    if (host.isEmpty()) { m_skinStatus->setText("请先选择换肤宿主 league-skin-core-host.exe。"); return; }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(host, {"catalog"});
    if (!p.waitForStarted(3000)) { m_skinStatus->setText("无法启动宿主：" + p.errorString()); return; }
    if (!p.waitForFinished(20000)) { p.kill(); m_skinStatus->setText("宿主执行超时。"); return; }
    const QByteArray out = p.readAllStandardOutput();
    m_skinCatalog->setPlainText(QString::fromLocal8Bit(out).trimmed());
    QJsonDocument doc = QJsonDocument::fromJson(out);
    int count = 0;
    if (doc.isObject()) {
        const QJsonObject o = doc.object();
        count = o.value("entries").toArray().size();
        if (count == 0) count = o.value("count").toInt();
    }
    m_skinStatus->setText(count > 0 ? QString("已读取皮肤目录，共 %1 项。")
                                         .arg(count)
                                     : "已读取，请在上方查看宿主返回内容。");
}

void LeagueTab::skinApply()
{
    const QString host = skinHost();
    const QString entryId = m_skinChampId ? m_skinChampId->text().trimmed() : QString();
    if (host.isEmpty()) { m_skinStatus->setText("请先选择换肤宿主。"); return; }
    if (entryId.isEmpty()) { m_skinStatus->setText("请输入要装备的皮肤/条目 ID。"); return; }
    // 编辑流程采用与 C# 一致的方式：先用 catalog 拿到 session，再执行 entry 应用。
    // 这里提供直接调用 host 的命令行通道，完整 session 编排可参照 C# ApplyAsync 扩展。
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(host, {"entry", entryId});
    if (!p.waitForStarted(3000)) { m_skinStatus->setText("无法启动宿主：" + p.errorString()); return; }
    if (!p.waitForFinished(20000)) { p.kill(); m_skinStatus->setText("宿主执行超时。"); return; }
    m_skinCatalog->setPlainText(QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed());
    m_skinStatus->setText("装备命令已下发，结果见上方。");
}

void LeagueTab::skinRestore()
{
    const QString host = skinHost();
    if (host.isEmpty()) { m_skinStatus->setText("请先选择换肤宿主。"); return; }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(host, {"restore"});
    if (!p.waitForStarted(3000)) { m_skinStatus->setText("无法启动宿主：" + p.errorString()); return; }
    if (!p.waitForFinished(20000)) { p.kill(); m_skinStatus->setText("宿主执行超时。"); return; }
    m_skinCatalog->setPlainText(QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed());
    m_skinStatus->setText("还原命令已下发，结果见上方。");
}

QWidget *LeagueTab::buildSkinPage()
{
    auto *page = new QWidget;
    auto *col = new QVBoxLayout(page);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);

    const QString editStyle = "QLineEdit{background:#171d24;border:1px solid #2a323b;"
                              "border-radius:6px;padding:8px;}";

    auto *host = new QGroupBox("换肤核心宿主（league-skin-core-host.exe）");
    auto *hl = new QVBoxLayout(host);
    auto *desc = new QLabel("下方操作会调用独立的原生换肤宿主进程，并以 JSON 与之通信。"
                            "若工程内尚未放置该宿主二进制，请先选择其路径。");
    desc->setWordWrap(true);
    desc->setStyleSheet("color:#8b95a1;");
    hl->addWidget(desc);
    auto *hrow = new QHBoxLayout;
    m_skinHostPath = new QLineEdit;
    m_skinHostPath->setPlaceholderText("league-skin-core-host.exe 完整路径");
    m_skinHostPath->setText(QCoreApplication::applicationDirPath()
                            + QStringLiteral("/tools/SkinCore/league-skin-core-host.exe"));
    m_skinHostPath->setStyleSheet(editStyle);
    hrow->addWidget(m_skinHostPath, 1);
    auto *hb = new QPushButton("浏览…");
    hb->setCursor(Qt::PointingHandCursor);
    connect(hb, &QPushButton::clicked, this, &LeagueTab::browseSkinHost);
    hrow->addWidget(hb);
    hl->addLayout(hrow);
    col->addWidget(host);

    auto *ops = new QGroupBox("皮肤操作");
    auto *ol = new QVBoxLayout(ops);
    auto *crow = new QHBoxLayout;
    crow->addWidget(new QLabel("条目 ID："));
    m_skinChampId = new QLineEdit;
    m_skinChampId->setPlaceholderText("装备用：catalog 中看到的皮肤/条目 ID");
    m_skinChampId->setStyleSheet(editStyle);
    crow->addWidget(m_skinChampId, 1);
    ol->addLayout(crow);

    auto *btnRow = new QHBoxLayout;
    auto *bCatalog = new QPushButton("读取皮肤目录");
    auto *bApply = new QPushButton("应用皮肤");
    auto *bRestore = new QPushButton("还原");
    auto *bStatus = new QPushButton("宿主状态");
    for (auto *b : {bCatalog, bApply, bRestore, bStatus}) b->setCursor(Qt::PointingHandCursor);
    btnRow->addWidget(bCatalog); btnRow->addWidget(bApply);
    btnRow->addWidget(bRestore); btnRow->addWidget(bStatus);
    btnRow->addStretch(1);
    ol->addLayout(btnRow);
    connect(bCatalog, &QPushButton::clicked, this, &LeagueTab::skinCatalog);
    connect(bApply, &QPushButton::clicked, this, &LeagueTab::skinApply);
    connect(bRestore, &QPushButton::clicked, this, &LeagueTab::skinRestore);
    connect(bStatus, &QPushButton::clicked, this, &LeagueTab::skinStatus);
    m_skinStatus = new QLabel("尚未选择换肤宿主。");
    m_skinStatus->setWordWrap(true);
    m_skinStatus->setStyleSheet("color:#8b95a1;");
    ol->addWidget(m_skinStatus);
    col->addWidget(ops);

    m_skinCatalog = new QTextEdit;
    m_skinCatalog->setReadOnly(true);
    m_skinCatalog->setPlaceholderText("宿主返回的 JSON / 皮肤目录…");
    m_skinCatalog->setStyleSheet("QTextEdit{background:#10151a;border:1px solid #2a323b;"
                                 "border-radius:6px;color:#cfe3d8;}");
    col->addWidget(m_skinCatalog, 1);
    return page;
}