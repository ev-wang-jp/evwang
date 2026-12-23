#ifndef LIVEAPI_H
#define LIVEAPI_H

#include <QObject>
#include <QJsonObject>
#include <functional>

class QNetworkReply;

// 在线版业务接口封装（聊天 + 视频会议）。
//
// 本地 FastAPI 后端已移除，此封装保留用于前端联调/演示（api.html 无对应端点）。
// 复用鉴权服务同一 baseUrl（QSettings: auth/server/baseUrl，默认 http://127.0.0.1:8080）。
// 请求走 AppNetwork（全局 QNetworkAccessManager），异步返回，经信号回调。
//
// 聊天接口：
//   fetchChannels()  → channelsReceived({channels:[...], defaultChannelId})
//   createGroup(name) → groupCreated({id, name})
//   fetchHistory(id) → historyReceived({channelId, messages:[...]})
//   sendMessage(id, text) → messageSent({ok, message, ...})
// 视频接口：
//   fetchRooms()      → roomsReceived({rooms:[...]})
//   createRoom(name)  → roomCreated({roomId, roomNo, isHost, host,...})
//   enterRoom(roomNo) → roomEntered({roomNo, host, isHost, members,...})
//   leaveRoom(roomNo) → (无需处理返回值)
class LiveService : public QObject
{
    Q_OBJECT

public:
    static LiveService *instance();
    static QString baseUrl();            // 复用 auth/server/baseUrl
    void setToken(const QString &t);     // 可选：登录后可携带 Bearer token
    QString token() const;

    // ---- 聊天 ----
    void fetchChannels();
    void createGroup(const QString &name);
    void fetchFriends();
    void openDirect(const QString &peerId);
    void fetchHistory(const QString &channelId);
    void sendMessage(const QString &channelId, const QString &content);

    // ---- 视频 ----
    void fetchRooms();
    void createRoom(const QString &name);
    void enterRoom(const QString &roomNo);
    void leaveRoom(const QString &roomNo);
    void closeRoom(const QString &roomNo);
    void renameRoom(const QString &roomNo, const QString &newName);

    // ---- 开黑大厅 ----
    void createSquad(const QString &title, const QString &desc);
    void listSquads(const QString &type);   // ""=全部, "my"=我加入的
    void joinSquad(const QString &code, const QString &squadId);
    void leaveSquad(const QString &squadId);
    void squadMembers(const QString &squadId);
    void closeSquad(const QString &squadId);

signals:
    void channelsReceived(const QJsonObject &data);
    void groupCreated(const QJsonObject &data);
    void friendsReceived(const QJsonObject &data);
    void directOpened(const QJsonObject &data);
    void historyReceived(const QJsonObject &data);
    void messageSent(const QJsonObject &data);
    void roomsReceived(const QJsonObject &data);
    void roomCreated(const QJsonObject &data);
    void roomEntered(const QJsonObject &data);
    // 视频：离开/关闭直播间完成、改名成功（用于在回调后再刷新列表，避免竞态）
    void roomLeft(const QString &roomNo);
    void roomClosed(const QString &roomNo);
    void roomRenamed(const QString &roomNo, const QString &newName);
    // 开黑大厅回调
    void squadCreated(const QJsonObject &data);
    void squadsReceived(const QJsonObject &data);
    void squadJoined(const QJsonObject &data);
    void squadLeft(const QString &squadId);
    void squadMembersReceived(const QJsonObject &data);
    void squadClosed(const QString &squadId);
    void requestError(const QString &path, const QString &message);

private:
    explicit LiveService(QObject *parent = nullptr);

    void get(const QString &path,
             const std::function<void(const QJsonObject &, int)> &cb);
    void post(const QString &path, const QJsonObject &body,
              const std::function<void(const QJsonObject &, int)> &cb);

    QString m_token;
};

#endif // LIVEAPI_H