#include "liveapi.h"

#include "appnetwork.h"

#include <QUrl>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkReply>
#include <QSettings>

namespace {
const char *kChannelsPath  = "/api/v1/chat/channels";
const char *kGroupPath     = "/api/v1/chat/groups";
const char *kFriendsPath   = "/api/v1/chat/friends";
const char *kDirectPath    = "/api/v1/chat/direct";
const char *kHistoryPath   = "/api/v1/chat/history";
const char *kSendMsgPath   = "/api/v1/chat/messages";
const char *kRoomsPath     = "/api/v1/meeting/rooms";
const char *kRoomPath      = "/api/v1/meeting/room";
const char *kLeaveRoomPath = "/api/v1/meeting/leave";
const char *kCloseRoomPath = "/api/v1/meeting/close";
const char *kRenameRoomPath = "/api/v1/meeting/rename";
const char *kSquadCreatePath = "/api/v1/squad/create";
const char *kSquadListPath   = "/api/v1/squad/list";
const char *kSquadJoinPath   = "/api/v1/squad/join";
const char *kSquadLeavePath  = "/api/v1/squad/leave";
const char *kSquadMembersPath = "/api/v1/squad/members";
const char *kSquadClosePath  = "/api/v1/squad/close";
} // namespace

LiveService *LiveService::instance()
{
    static LiveService svc;
    return &svc;
}

QString LiveService::baseUrl()
{
    QSettings s;
    QString v = s.value("auth/server/baseUrl").toString().trimmed();
    // 生产：Nginx(80) 反代到后端 127.0.0.1:8080，客户端统一走 80 端口。
    return v.isEmpty() ? QStringLiteral("http://evwang.top") : v;
}

void LiveService::setToken(const QString &t) { m_token = t; }
QString LiveService::token() const { return m_token; }

LiveService::LiveService(QObject *parent)
    : QObject(parent)
{
}

void LiveService::get(const QString &path,
                      const std::function<void(const QJsonObject &, int)> &cb)
{
    const QUrl url(baseUrl() + path);
    QNetworkRequest req(url);
    req.setTransferTimeout(15000);
    if (!m_token.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QNetworkReply *reply = AppNetwork::instance()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, cb]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError) {
            emit requestError(path, reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(data).object(), status);
    });
}

void LiveService::post(const QString &path, const QJsonObject &body,
                       const std::function<void(const QJsonObject &, int)> &cb)
{
    const QUrl url(baseUrl() + path);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setTransferTimeout(15000);
    if (!m_token.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = AppNetwork::instance()->post(req, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, cb]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError) {
            emit requestError(path, reply->errorString());
            return;
        }
        cb(QJsonDocument::fromJson(data).object(), status);
    });
}

// ---- 聊天 ----
void LiveService::fetchChannels()
{
    get(QString::fromLatin1(kChannelsPath),
        [this](const QJsonObject &o, int) { emit channelsReceived(o); });
}

void LiveService::createGroup(const QString &name)
{
    QJsonObject body;
    body.insert("name", name);
    post(QString::fromLatin1(kGroupPath), body,
         [this](const QJsonObject &o, int) { emit groupCreated(o); });
}

void LiveService::fetchFriends()
{
    get(QString::fromLatin1(kFriendsPath),
        [this](const QJsonObject &o, int) { emit friendsReceived(o); });
}

void LiveService::openDirect(const QString &peerId)
{
    QJsonObject body;
    body.insert("peerId", peerId);
    post(QString::fromLatin1(kDirectPath), body,
         [this](const QJsonObject &o, int) { emit directOpened(o); });
}

void LiveService::fetchHistory(const QString &channelId)
{
    get(QString::fromLatin1(kHistoryPath)
            + QStringLiteral("?channelId=") + QUrl::toPercentEncoding(channelId),
        [this](const QJsonObject &o, int) { emit historyReceived(o); });
}

void LiveService::sendMessage(const QString &channelId, const QString &content)
{
    QJsonObject body;
    body.insert("channelId", channelId);
    body.insert("content", content);
    post(QString::fromLatin1(kSendMsgPath), body,
         [this](const QJsonObject &o, int) { emit messageSent(o); });
}

// ---- 视频 ----
void LiveService::fetchRooms()
{
    get(QString::fromLatin1(kRoomsPath),
        [this](const QJsonObject &o, int) { emit roomsReceived(o); });
}

void LiveService::createRoom(const QString &name)
{
    QJsonObject body;
    body.insert("name", name);
    post(QString::fromLatin1(kRoomsPath), body,
         [this](const QJsonObject &o, int) { emit roomCreated(o); });
}

void LiveService::enterRoom(const QString &roomNo)
{
    get(QString::fromLatin1(kRoomPath) + QStringLiteral("?roomNo=")
            + QUrl::toPercentEncoding(roomNo),
        [this](const QJsonObject &o, int) { emit roomEntered(o); });
}

void LiveService::leaveRoom(const QString &roomNo)
{
    QJsonObject body;
    body.insert("roomNo", roomNo);
    post(QString::fromLatin1(kLeaveRoomPath), body,
         [this, roomNo](const QJsonObject &, int) { emit roomLeft(roomNo); });
}

void LiveService::closeRoom(const QString &roomNo)
{
    QJsonObject body;
    body.insert("roomNo", roomNo);
    post(QString::fromLatin1(kCloseRoomPath), body,
         [this, roomNo](const QJsonObject &, int) { emit roomClosed(roomNo); });
}

void LiveService::renameRoom(const QString &roomNo, const QString &newName)
{
    QJsonObject body;
    body.insert("roomNo", roomNo);
    body.insert("name", newName);
    post(QString::fromLatin1(kRenameRoomPath), body,
         [this, roomNo, newName](const QJsonObject &, int) { emit roomRenamed(roomNo, newName); });
}

// ---- 开黑大厅 ----
void LiveService::createSquad(const QString &title, const QString &desc)
{
    QJsonObject body;
    body.insert("title", title);
    body.insert("desc", desc);
    post(QString::fromLatin1(kSquadCreatePath), body,
         [this](const QJsonObject &o, int) { emit squadCreated(o); });
}

void LiveService::listSquads(const QString &type)
{
    QString path = QString::fromLatin1(kSquadListPath);
    if (!type.isEmpty())
        path += QStringLiteral("?type=") + QUrl::toPercentEncoding(type);
    get(path, [this](const QJsonObject &o, int) { emit squadsReceived(o); });
}

void LiveService::joinSquad(const QString &code, const QString &squadId)
{
    QJsonObject body;
    if (!code.isEmpty()) body.insert("code", code);
    if (!squadId.isEmpty()) body.insert("squadId", squadId);
    post(QString::fromLatin1(kSquadJoinPath), body,
         [this](const QJsonObject &o, int) { emit squadJoined(o); });
}

void LiveService::leaveSquad(const QString &squadId)
{
    QJsonObject body;
    body.insert("squadId", squadId);
    post(QString::fromLatin1(kSquadLeavePath), body,
         [this, squadId](const QJsonObject &, int) { emit squadLeft(squadId); });
}

void LiveService::squadMembers(const QString &squadId)
{
    get(QString::fromLatin1(kSquadMembersPath) + QStringLiteral("?squadId=")
            + QUrl::toPercentEncoding(squadId),
        [this](const QJsonObject &o, int) { emit squadMembersReceived(o); });
}

void LiveService::closeSquad(const QString &squadId)
{
    QJsonObject body;
    body.insert("squadId", squadId);
    post(QString::fromLatin1(kSquadClosePath), body,
         [this, squadId](const QJsonObject &, int) { emit squadClosed(squadId); });
}