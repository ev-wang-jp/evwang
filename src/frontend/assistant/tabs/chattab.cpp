#include "chattab.h"

#include "videomeetingtab.h"
#include "../common/liveapi.h"
#include "../common/authmanager.h"

#include <QTextEdit>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QInputDialog>
#include <QSplitter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollBar>
#include <QFont>
#include <QTextCursor>
#include <QTextCharFormat>
#include <QJsonArray>
#include <QJsonValue>
#include <QStackedWidget>
#include <QColor>
#include <QButtonGroup>
#include <QMenu>
#include <QGridLayout>
#include <QToolButton>
#include <QWidgetAction>
#include <QPoint>

namespace {
// item 标记角色：UserRole 存会话类型，UserRole+1 存 channelId
constexpr int kRoleType = int(Qt::UserRole);
constexpr int kRoleId   = int(Qt::UserRole) + 1;
constexpr int kRoleHeader = -1;  // 分栏标题，不可作为会话
const char *const kDirectHeaderText = "── 单聊 ──";
const char *const kGroupHeaderText  = "── 群聊 ──";

void appendRichBubble(QTextEdit *area, const QString &sender, const QString &text, bool mine)
{
    const QColor senderColor = mine ? QColor(QStringLiteral("#4a9eff"))
                                    : QColor(QStringLiteral("#58c49a"));
    QTextCursor cur = area->textCursor();
    cur.movePosition(QTextCursor::End);
    QTextCharFormat sendFmt;
    sendFmt.setForeground(senderColor);
    sendFmt.setFontWeight(QFont::Bold);
    QTextCharFormat textFmt;
    textFmt.setForeground(QColor(QStringLiteral("#dfe6ee")));
    cur.insertText(QStringLiteral("  %1").arg(sender), sendFmt);
    cur.insertBlock();
    cur.insertText(text, textFmt);
    cur.insertBlock();
    area->setTextCursor(cur);
    area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
}

QListWidgetItem *makeHeaderItem(const QString &text)
{
    auto *it = new QListWidgetItem(text);
    it->setFlags(Qt::NoItemFlags);
    it->setForeground(QColor(QStringLiteral("#8b95a1")));
    it->setData(kRoleType, kRoleHeader);
    return it;
}

QListWidgetItem *findSessionByChannel(QListWidget *list, const QString &channelId)
{
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem *it = list->item(i);
        if (!(it->flags() & Qt::ItemIsSelectable)) continue;
        if (it->data(kRoleId).toString() == channelId)
            return it;
    }
    return nullptr;
}

} // namespace

ChatTab::ChatTab(QWidget *parent)
    : QWidget(parent)
    , m_api(LiveService::instance())
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(buildSessionPanel());
    splitter->addWidget(buildChatPanel());
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);

    // 页面切换：0=聊天下级页，1=视频会议（由「加入视频会议」按钮进入）
    auto *chatPage = new QWidget;
    auto *chatPageLay = new QVBoxLayout(chatPage);
    chatPageLay->setContentsMargins(0, 0, 0, 0);
    chatPageLay->setSpacing(0);
    chatPageLay->addWidget(splitter);

    m_rootStack = new QStackedWidget(this);
    m_rootStack->addWidget(chatPage);
    m_video = new VideoMeetingTab(this);
    m_rootStack->addWidget(m_video);
    connect(m_video, &VideoMeetingTab::meetingExited, this, [this]() {
        if (m_rootStack)
            m_rootStack->setCurrentIndex(0);
    });

    root->addWidget(m_rootStack, 1);

    connect(m_api, &LiveService::channelsReceived, this, &ChatTab::onChannels);
    connect(m_api, &LiveService::friendsReceived, this, &ChatTab::onFriends);
    connect(m_api, &LiveService::directOpened, this, &ChatTab::onDirectOpened);
    connect(m_api, &LiveService::groupCreated, this, &ChatTab::onGroupCreated);
    connect(m_api, &LiveService::historyReceived, this, &ChatTab::onHistory);
    connect(m_api, &LiveService::messageSent, this, &ChatTab::onMessageSent);

    connect(AuthManager::instance(), &AuthManager::authorizationChanged,
            this, &ChatTab::onAuthChanged);
    if (AuthManager::instance()->isAuthorized())
        onAuthChanged(true);
}

void ChatTab::onAuthChanged(bool authorized)
{
    if (authorized) {
        m_api->fetchChannels();   // 仅按项目拉取群组，不加载联系人/单聊
    } else {
        m_sessionList->clear();
        m_contactList->clear();
        m_messageArea->clear();
        m_chatHeader->setText(tr("请选择会话"));
        m_currentChannel.clear();
        m_currentSession.clear();
        m_currentType.clear();
        if (m_videoBtn)
            m_videoBtn->setEnabled(false);
        if (m_rootStack)
            m_rootStack->setCurrentIndex(0);
    }
}

void ChatTab::setLeftTab(int id)
{
    if (m_pages) m_pages->setCurrentIndex(id);
}

// 左侧面板：顶部「会话/联系人」二选一 + 对应列表
QWidget *ChatTab::buildSessionPanel()
{
    auto *panel = new QWidget;
    panel->setMinimumWidth(230);
    panel->setMaximumWidth(320);

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    // QQ 风格左侧导航（会话 / 联系人）
    auto *nav = new QHBoxLayout;
    nav->setSpacing(0);
    const char *navStyle =
        "QPushButton{border:none;background:#171d24;color:#9aa6b2;padding:8px 0;font-size:13px;}"
        "QPushButton:checked{background:#2f3946;color:#ffffff;font-weight:bold;border-radius:6px;}";
    auto *btnSessions = new QPushButton(tr("项目群聊"));
    for (auto *b : {btnSessions}) {
        b->setCheckable(true);
        b->setStyleSheet(navStyle);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        nav->addWidget(b, 1);
    }
    auto *grp = new QButtonGroup(this);
    grp->setExclusive(true);
    grp->addButton(btnSessions, 0);
    btnSessions->setChecked(true);
    layout->addLayout(nav);

    m_pages = new QStackedWidget;
    const char *listStyle =
        "QListWidget{background:#171d24;border:1px solid #2a323b;border-radius:8px;outline:none;}"
        "QListWidget::item{padding:10px;border-radius:6px;color:#dfe6ee;}"
        "QListWidget::item:hover{background:#1f2730;}"
        "QListWidget::item:selected{background:#2f3946;color:#ffffff;}";

    m_sessionList = new QListWidget;
    m_sessionList->setStyleSheet(listStyle);
    m_sessionList->setMinimumHeight(280);

    m_contactList = new QListWidget;
    m_contactList->setStyleSheet(listStyle);
    m_contactList->setMinimumHeight(280);

    m_pages->addWidget(m_sessionList);   // index 0：会话
    m_pages->addWidget(m_contactList);   // index 1：联系人
    layout->addWidget(m_pages, 1);

    connect(grp, static_cast<void(QButtonGroup::*)(int)>(&QButtonGroup::idClicked),
            this, &ChatTab::setLeftTab);
    connect(m_sessionList, &QListWidget::currentItemChanged,
            this, &ChatTab::onSessionSelected);
    connect(m_contactList, &QListWidget::currentItemChanged,
            this, &ChatTab::onContactSelected);
    return panel;
}

QWidget *ChatTab::buildChatPanel()
{
    auto *panel = new QWidget;
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    m_chatHeader = new QLabel(tr("请选择会话"));
    m_chatHeader->setStyleSheet(
        "background:#171d24;border:1px solid #2a323b;border-radius:8px;color:#dfe6ee;"
        "padding:8px 12px;font-weight:bold;");

    m_videoBtn = new QPushButton(tr("📹 加入视频会议"));
    m_videoBtn->setToolTip(tr("为当前项目创建/加入专属视频组，一个项目对应一个视频组"));
    m_videoBtn->setCursor(Qt::PointingHandCursor);
    m_videoBtn->setFocusPolicy(Qt::NoFocus);
    m_videoBtn->setEnabled(false); // 未选中项目前不可用
    m_videoBtn->setStyleSheet(
        "QPushButton{background:#4a9eff;color:#ffffff;font-weight:bold;border:none;"
        "border-radius:8px;padding:0 18px;font-size:13px;}"
        "QPushButton:hover{background:#66adff;}"
        "QPushButton:disabled{background:#2a323b;color:#7d8794;}");

    auto *headerRow = new QHBoxLayout;
    headerRow->setSpacing(8);
    headerRow->addWidget(m_chatHeader, 1);
    headerRow->addWidget(m_videoBtn);
    layout->addLayout(headerRow);

    connect(m_videoBtn, &QPushButton::clicked, this, &ChatTab::joinMeeting);

    m_messageArea = new QTextEdit;
    m_messageArea->setObjectName("chatMessageArea");
    m_messageArea->setReadOnly(true);
    m_messageArea->setStyleSheet(
        "QTextEdit{background:#171d24;border:1px solid #2a323b;border-radius:8px;"
        "padding:8px;color:#dfe6ee;}");
    layout->addWidget(m_messageArea, 1);

    auto *inputRow = new QHBoxLayout;
    inputRow->setSpacing(6);

    auto *fileBtn = new QPushButton(tr("📎"));
    fileBtn->setStyleSheet(
        "QPushButton{background:#262e37;color:#dfe6ee;border:none;border-radius:6px;"
        "padding:8px 10px;font-size:14px;}"
        "QPushButton:hover{background:#2f3946;}");
    fileBtn->setCursor(Qt::PointingHandCursor);
    fileBtn->setFocusPolicy(Qt::NoFocus);

    auto *emojiBtn = new QPushButton(tr("😊"));
    emojiBtn->setStyleSheet(fileBtn->styleSheet());
    emojiBtn->setCursor(Qt::PointingHandCursor);
    emojiBtn->setFocusPolicy(Qt::NoFocus);
    emojiBtn->setToolTip(tr("插入表情"));
    connect(emojiBtn, &QPushButton::clicked, this, [this, emojiBtn]() {
        QMenu menu(this);
        menu.setStyleSheet(
            "QMenu{background:#1a2028;border:1px solid #2a323b;}"
            "QMenu::item{padding:4px 10px;}");
        auto *gridWidget = new QWidget(&menu);
        auto *grid = new QGridLayout(gridWidget);
        grid->setContentsMargins(6, 6, 6, 6);
        grid->setSpacing(2);
        static const QStringList emojis = {
            QStringLiteral("😀"), QStringLiteral("😁"), QStringLiteral("😂"),
            QStringLiteral("🤣"), QStringLiteral("😊"), QStringLiteral("😍"),
            QStringLiteral("😘"), QStringLiteral("😜"), QStringLiteral("🤔"),
            QStringLiteral("😎"), QStringLiteral("🥳"), QStringLiteral("😭"),
            QStringLiteral("😡"), QStringLiteral("👍"), QStringLiteral("👎"),
            QStringLiteral("👏"), QStringLiteral("🙏"), QStringLiteral("💪"),
            QStringLiteral("❤️"), QStringLiteral("💔"), QStringLiteral("🎉"),
            QStringLiteral("🔥"), QStringLiteral("⭐"), QStringLiteral("✅"),
            QStringLiteral("❌"), QStringLiteral("❓"), QStringLiteral("❗"),
            QStringLiteral("💯"), QStringLiteral("🍺"), QStringLiteral("☕"),
            QStringLiteral("🌹"), QStringLiteral("🌙"),
        };
        for (int i = 0; i < emojis.size(); ++i) {
            auto *b = new QToolButton(gridWidget);
            b->setText(emojis.at(i));
            b->setStyleSheet(
                "QToolButton{font-size:18px;border:none;background:transparent;}"
                "QToolButton:hover{background:#2f3946;border-radius:4px;}");
            b->setCursor(Qt::PointingHandCursor);
            grid->addWidget(b, i / 8, i % 8);
            const QString emoji = emojis.at(i);
            connect(b, &QToolButton::clicked, this, [this, &menu, emoji]() {
                m_input->insert(emoji);
                menu.close();
            });
        }
        auto *act = new QWidgetAction(&menu);
        act->setDefaultWidget(gridWidget);
        menu.addAction(act);
        menu.exec(emojiBtn->mapToGlobal(QPoint(0, emojiBtn->height())));
    });

    m_input = new QLineEdit;
    m_input->setPlaceholderText(tr("输入消息…"));
    m_input->setStyleSheet(
        "QLineEdit{background:#171d24;border:1px solid #2a323b;border-radius:6px;"
        "padding:8px 10px;color:#dfe6ee;}"
        "QLineEdit:focus{border-color:#4a9eff;}");

    auto *sendBtn = new QPushButton(tr("发送"));
    sendBtn->setStyleSheet(
        "QPushButton{background:#4a9eff;color:#ffffff;font-weight:bold;border:none;"
        "border-radius:6px;padding:8px 18px;}"
        "QPushButton:hover{background:#66adff;}");
    sendBtn->setCursor(Qt::PointingHandCursor);
    sendBtn->setFocusPolicy(Qt::NoFocus);

    inputRow->addWidget(fileBtn);
    inputRow->addWidget(emojiBtn);
    inputRow->addWidget(m_input, 1);
    inputRow->addWidget(sendBtn);
    layout->addLayout(inputRow);

    connect(sendBtn, &QPushButton::clicked, this, &ChatTab::sendMessage);
    connect(m_input, &QLineEdit::returnPressed, this, &ChatTab::sendMessage);

    return panel;
}

// 会话列表：仅按项目为单位展示（一个项目 = 一个群组，成员自动在其中）
void ChatTab::onChannels(const QJsonObject &data)
{
    m_sessionList->clear();
    const QJsonArray channels = data.value("channels").toArray();

    QListWidgetItem *firstItem = nullptr;

    for (const QJsonValue &v : channels) {
        const QJsonObject o = v.toObject();
        if (o.value("type").toString() != QStringLiteral("project")) continue;
        auto *it = new QListWidgetItem(QStringLiteral("📦 ") + o.value("name").toString(),
                                       m_sessionList);
        it->setData(kRoleType, QStringLiteral("project"));
        it->setData(kRoleId, o.value("id").toString());
        if (!firstItem) firstItem = it;
    }

    // 默认选中第一个项目群；已打开某群时保持当前选择
    if (!m_currentChannel.isEmpty() && m_sessionList->count()) {
        for (int i = 0; i < m_sessionList->count(); ++i) {
            QListWidgetItem *it = m_sessionList->item(i);
            if (it->data(kRoleId).toString() == m_currentChannel) {
                m_sessionList->setCurrentItem(it);
                return;
            }
        }
    }
    if (firstItem)
        m_sessionList->setCurrentItem(firstItem);
    else {
        m_currentChannel.clear();
        m_currentSession.clear();
        m_currentType.clear();
    }
}

void ChatTab::onFriends(const QJsonObject &data)
{
    m_contactList->clear();
    const QJsonArray friends = data.value("friends").toArray();
    for (const QJsonValue &v : friends) {
        const QJsonObject o = v.toObject();
        auto *it = new QListWidgetItem(o.value("name").toString(), m_contactList);
        it->setData(kRoleId, o.value("id").toString());
    }
}

void ChatTab::onContactSelected(QListWidgetItem *current, QListWidgetItem * /*previous*/)
{
    if (!current || !(current->flags() & Qt::ItemIsSelectable)) return;
    const QString peerId = current->data(kRoleId).toString();
    if (peerId.isEmpty()) return;
    m_pendingPeerId = peerId;
    m_api->openDirect(peerId);
}

void ChatTab::onDirectOpened(const QJsonObject &data)
{
    const QString id = data.value("id").toString();
    const QString name = data.value("name").toString();
    if (id.isEmpty()) return;

    // 已有会话 → 选中它
    if (QListWidgetItem *it = findSessionByChannel(m_sessionList, id)) {
        setLeftTab(0);
        m_sessionList->setCurrentItem(it);
        return;
    }
    // 否则插入到「单聊」分栏下，再选中（直接进入历史）
    QListWidgetItem *anchor = nullptr;
    for (int i = 0; i < m_sessionList->count(); ++i) {
        QListWidgetItem *it = m_sessionList->item(i);
        if (!(it->flags() & Qt::ItemIsSelectable)) continue;
        if (it->data(kRoleType).toString() == QStringLiteral("direct"))
            anchor = it;
    }
    setLeftTab(0);
    auto *it = new QListWidgetItem(name.isEmpty() ? m_pendingPeerId : name);
    it->setData(kRoleType, QStringLiteral("direct"));
    it->setData(kRoleId, id);
    if (anchor)
        m_sessionList->insertItem(m_sessionList->row(anchor) + 1, it);
    else
        m_sessionList->insertItem(0, it);
    m_sessionList->setCurrentItem(it);
}

void ChatTab::onGroupCreated(const QJsonObject &data)
{
    const QString id = data.value("id").toString();
    const QString name = data.value("name").toString();
    if (id.isEmpty()) return;
    if (QListWidgetItem *it = findSessionByChannel(m_sessionList, id)) {
        setLeftTab(0);
        m_sessionList->setCurrentItem(it);
        return;
    }
    setLeftTab(0);
    auto *it = new QListWidgetItem(name);
    it->setData(kRoleType, QStringLiteral("group"));
    it->setData(kRoleId, id);
    m_sessionList->addItem(it);
    m_sessionList->setCurrentItem(it);
}

void ChatTab::openChannel(const QString &channelId, const QString &name, const QString &type)
{
    m_currentSession = name;
    m_currentChannel = channelId;
    m_currentType = type;
    const QString prefix = (type == QStringLiteral("direct")) ? tr("单聊")
                         : (type == QStringLiteral("project")) ? tr("项目群")
                         : (type == QStringLiteral("group")) ? tr("群聊") : tr("频道");
    m_chatHeader->setText(tr("%1：%2").arg(prefix, name));
    if (m_videoBtn)
        m_videoBtn->setEnabled(!channelId.isEmpty() && type == QStringLiteral("project"));
    m_messageArea->clear();
    if (!channelId.isEmpty())
        m_api->fetchHistory(channelId);
}

// 「加入视频会议」：仅项目群可进入，切到视频页并按当前项目创建/加入专属视频组
void ChatTab::joinMeeting()
{
    if (m_currentType != QStringLiteral("project") || m_currentChannel.isEmpty())
        return;
    if (!m_video || !m_rootStack)
        return;
    m_rootStack->setCurrentIndex(1);
    QString projectName = m_currentSession;
    projectName.remove(QStringLiteral("📦 ")); // 去掉会话列表展示前缀
    m_video->joinProjectMeeting(projectName);
}

void ChatTab::onSessionSelected(QListWidgetItem *current, QListWidgetItem * /*previous*/)
{
    if (!current || !(current->flags() & Qt::ItemIsSelectable)) return;
    openChannel(current->data(kRoleId).toString(), current->text(),
                current->data(kRoleType).toString());
}

void ChatTab::onHistory(const QJsonObject &data)
{
    if (data.value("channelId").toString() != m_currentChannel)
        return;
    m_messageArea->clear();
    showSessionMessages(data.value("messages").toArray());
}

void ChatTab::showSessionMessages(const QJsonArray &messages)
{
    for (const QJsonValue &v : messages) {
        const QJsonObject o = v.toObject();
        const QString sender = o.value("sender").toString();
        const QString text = o.value("text").toString();
        appendMessageBubble(sender.isEmpty() ? QStringLiteral("未知") : sender, text,
                            o.value("mine").toBool());
    }
}

void ChatTab::sendMessage()
{
    const QString text = m_input->text().trimmed();
    if (text.isEmpty() || m_currentChannel.isEmpty())
        return;
    appendMessageBubble(tr("我"), text, true);
    m_input->clear();
    m_api->sendMessage(m_currentChannel, text);
}

void ChatTab::onMessageSent(const QJsonObject &data)
{
    const QString reply = data.value("message").toString();
    if (!reply.isEmpty())
        appendMessageBubble(tr("对方"), reply, false);
}

void ChatTab::createGroup()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("创建群聊"),
                                               tr("输入群聊名："), QLineEdit::Normal,
                                               QString(), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    m_api->createGroup(name.trimmed());
}

void ChatTab::refreshChannels()
{
    m_api->fetchChannels();
}

void ChatTab::appendMessageBubble(const QString &sender, const QString &text, bool mine)
{
    appendRichBubble(m_messageArea, sender, text, mine);
}