#ifndef AITAB_H
#define AITAB_H

#include <QWidget>
#include <QVector>
#include <QByteArray>
#include <QIcon>

class QLineEdit;
class QTextBrowser;
class QPlainTextEdit;
class QPushButton;
class QNetworkReply;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QComboBox;
class QTreeWidget;
class QTreeWidgetItem;

// AI 聊天 tab：接入 OpenAI 兼容接口（DeepSeek / 豆包 / 中转等），SSE 流式。
// 支持多会话：左侧会话列表，可新建/切换/删除/清空，会话自动持久化本地。
class AITab : public QWidget
{
    Q_OBJECT

public:
    explicit AITab(QWidget *parent = nullptr);

private slots:
    void send();
    void stop();
    void onReadyData();
    void onReplyFinished();
    void newSession();
    void deleteSession();
    void clearSession();
    void onSessionChanged(QListWidgetItem *cur, QListWidgetItem *prev);
    void onModelChanged();
    // 工作目录 / 文件树（VSCode 风格）
    void browseDir();
    void openTypedDir();
    void onFileActivated(QTreeWidgetItem *item, int column);

private:
    struct Msg { QString role; QString content; };
    struct Session {
        QString id;            // 会话唯一 id
        QString title;         // 侧栏显示标题
        QVector<Msg> history;  // 发送给模型的上下文
        QVector<QPair<QString, QString>> bubbles; // (kind, 原文/转义内容)
    };

    Session &cur();
    const Session &cur() const;
    QString genSessionId() const;
    void loadSessions();
    void saveSessions();
    void switchTo(int index);
    void refreshSessionList();
    QString titleOf(const Session &s) const;
    void appendUser(const QString &text);
    void startAssistant();
    void appendDelta(const QString &text);
    void renderAll();
    void finishAssistant(const QString &status);

    // 工作目录帮助
    void loadDir(const QString &path);
    void populateDirRec(const QString &path, QTreeWidgetItem *parentItem, int depth);
    void attachFileToChat(const QString &path);
    QString workDirFilePath(const QTreeWidgetItem *item) const;

    // 配置
    QComboBox *m_model = nullptr;
    QLabel *m_status = nullptr;

    // 聊天
    QTextBrowser *m_chat = nullptr;
    QPlainTextEdit *m_input = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QListWidget *m_sessionList = nullptr;
    QPushButton *m_newBtn = nullptr;
    QPushButton *m_delBtn = nullptr;
    QPushButton *m_clearBtn = nullptr;

    // 文件 / 工作目录
    QLineEdit *m_workDir = nullptr;
    QPushButton *m_browseDirBtn = nullptr;
    QTreeWidget *m_fileTree = nullptr;
    QIcon m_dirIcon;
    QIcon m_fileIcon;

    // 多会话
    QVector<Session> m_sessions;
    int m_curIndex = -1;

    // SSE 流解析
    QNetworkReply *m_reply = nullptr;
    QByteArray m_bodyBuf;         // SSE 流增量缓冲
    QByteArray m_eventData;       // 当前事件累积的 data 行
    QString m_assistantText;
    bool m_running = false;
    bool m_switchingSessions = false;
};

#endif // AITAB_H