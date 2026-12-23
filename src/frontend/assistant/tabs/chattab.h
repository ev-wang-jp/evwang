#ifndef CHATTAB_H
#define CHATTAB_H

#include <QWidget>
#include <QJsonObject>
#include <QJsonArray>

class QTextEdit;
class QListWidget;
class QLineEdit;
class QPushButton;
class QListWidgetItem;
class QSplitter;
class QLabel;
class QStackedWidget;
class QButtonGroup;
class LiveService;
class VideoMeetingTab;

// 聊天 tab（对标 QQ，仅需单聊 + 群聊）：
//   - 左栏顶部「会话 / 联系人」二选一切换：
//       会话：全频道大群 + 单聊 + 群聊的会话列表（可点开看历史）；
//       联系人：所有注册用户（点一下即发起单聊）；
//   - 右栏：当前会话消息区 + 底部输入框。
// 数据全部经 evwang LiveService（/api/v1/chat/*），落库后端，不本地直连。
class ChatTab : public QWidget
{
    Q_OBJECT

public:
    explicit ChatTab(QWidget *parent = nullptr);

private slots:
    void onSessionSelected(QListWidgetItem *current, QListWidgetItem *previous);
    void onContactSelected(QListWidgetItem *current, QListWidgetItem *previous);
    void sendMessage();
    void createGroup();
    void onAuthChanged(bool authorized);
    // LiveService 回调
    void onChannels(const QJsonObject &data);
    void onFriends(const QJsonObject &data);
    void onDirectOpened(const QJsonObject &data);
    void onGroupCreated(const QJsonObject &data);
    void onHistory(const QJsonObject &data);
    void onMessageSent(const QJsonObject &data);
    void joinMeeting(); // 进入当前项目对应的视频会议

private:
    QWidget *buildSessionPanel();   // 左侧「会话/联系人」
    QWidget *buildChatPanel();      // 右侧聊天区
    void appendMessageBubble(const QString &sender, const QString &text, bool mine);
    void showSessionMessages(const QJsonArray &messages);
    void setLeftTab(int id);        // 0=会话 1=联系人
    void openChannel(const QString &channelId, const QString &name, const QString &type);
    void refreshChannels();

private:
    QStackedWidget *m_pages;      // 会话/联系人 两页
    QListWidget *m_sessionList;   // 会话列表
    QListWidget *m_contactList;   // 联系人列表
    QTextEdit *m_messageArea;     // 消息展示区
    QLineEdit *m_input;           // 输入框
    QLabel *m_chatHeader;         // 当前会话标题
    QString m_currentSession;     // 当前会话名（展示用）
    QString m_currentChannel;     // 当前会话 channelId
    QString m_currentType;        // all / direct / group
    QString m_pendingPeerId;      // 发起单聊待确认的 peerId
    LiveService *m_api;           // 后端业务接口封装

    // 视频会议集成（点击聊天区右上角「加入视频会议」进入对应项目的视频组）
    QStackedWidget *m_rootStack = nullptr; // 0=聊天下级页 1=视频会议
    VideoMeetingTab *m_video = nullptr;
    QPushButton *m_videoBtn = nullptr;     // 右上角「加入视频会议」按钮
};

#endif // CHATTAB_H