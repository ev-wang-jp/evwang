#include "restapi.h"

#include "appnetwork.h"

#include <QUrl>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>

namespace {
const char *kApiPrefix = "/api/v1";
} // namespace

RestApi *RestApi::instance()
{
    static RestApi svc;
    return &svc;
}

QString RestApi::baseUrl()
{
    QSettings s;
    QString v = s.value("auth/server/baseUrl").toString().trimmed();
    // 生产：Nginx(80) 反代到后端 127.0.0.1:8080，客户端统一走 80 端口。
    return v.isEmpty() ? QStringLiteral("http://evwang.top") : v;
}

void RestApi::setToken(const QString &t) { m_token = t; }
QString RestApi::token() const { return m_token; }

RestApi::RestApi(QObject *parent)
    : QObject(parent)
{
}

void RestApi::request(Method method, const QString &path, const QJsonObject &body,
                      const std::function<void(int, const QString &, const QJsonObject &)> &cb)
{
    const QUrl url(baseUrl() + path);
    QNetworkRequest req(url);
    req.setTransferTimeout(15000);
    if (!m_token.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = nullptr;
    switch (method) {
    case Get:
        req.setRawHeader("Content-Type", "application/json");
        reply = AppNetwork::instance()->get(req);
        break;
    case Delete:
        // Qt 的 deleteResource 允许携带请求体
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->sendCustomRequest(req, "DELETE", payload);
        break;
    case Post:
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->post(req, payload);
        break;
    case Put:
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->put(req, payload);
        break;
    }
    if (!reply)
        return;

    connect(reply, &QNetworkReply::finished, this, [reply, cb]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError) {
            cb(-1, reply->errorString(), QJsonObject());
            return;
        }
        // 解析统一响应 {code,message,data}
        QJsonObject obj = QJsonDocument::fromJson(data).object();
        if (obj.isEmpty()) {
            cb((status >= 200 && status < 300) ? 0 : status, QString(), QJsonObject());
            return;
        }
        int code = obj.contains("code")
                       ? obj.value("code").toInt()
                       : ((status >= 200 && status < 300) ? 0 : status);
        const QString msg = obj.value("message").toString();
        const QJsonValue dv = obj.value("data");
        const QJsonObject dataObj = dv.isObject() ? dv.toObject() : QJsonObject();
        cb(code, msg, dataObj);
    });
}

// 统一派发：把某次调用按键路由到 apiResult(key, data, error)
void RestApi::dispatch(const QString &key, Method method, const QString &path,
                       const QJsonObject &body,
                       QNetworkRequest *customReq, const QByteArray *rawBody)
{
    const QUrl url(baseUrl() + path);
    QNetworkRequest req = customReq ? *customReq : QNetworkRequest(url);
    if (customReq)
        req.setUrl(url);
    req.setTransferTimeout(15000);
    if (!m_token.isEmpty() && req.rawHeader("Authorization").isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    const QByteArray payload = rawBody ? *rawBody
                                       : QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = nullptr;
    switch (method) {
    case Get:
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->get(req);
        break;
    case Delete:
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->sendCustomRequest(req, "DELETE", payload);
        break;
    case Post:
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->post(req, payload);
        break;
    case Put:
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = AppNetwork::instance()->put(req, payload);
        break;
    }
    if (!reply)
        return;

    connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError) {
            emit apiResult(key, QJsonObject(), reply->errorString());
            return;
        }
        QJsonObject obj = QJsonDocument::fromJson(data).object();
        if (obj.isEmpty()) {
            emit apiResult(key, QJsonObject(),
                           (status >= 200 && status < 300) ? QString()
                               : QStringLiteral("HTTP %1").arg(status));
            return;
        }
        int code = obj.contains("code")
                       ? obj.value("code").toInt()
                       : ((status >= 200 && status < 300) ? 0 : status);
        const QString msg = obj.value("message").toString();
        const QJsonValue dv = obj.value("data");
        const QJsonObject dataObj = dv.isObject() ? dv.toObject() : QJsonObject();
        emit apiResult(key, dataObj, (code == 0) ? QString() : msg);
    });
}

// ================= auth / 账号 =================
void RestApi::registerAccount(const QString &account, const QString &password,
                              const QString &displayName, const QString &phone,
                              const QString &smsCode)
{
    QJsonObject b;
    b.insert("account", account);
    b.insert("password", password);
    b.insert("display_name", displayName);
    b.insert("phone", phone);
    b.insert("sms_code", smsCode);
    dispatch("users:register", Post, QStringLiteral("/api/v1/users/register"), b);
}

void RestApi::fetchUsers(const QString &keyword, const QString &role, const QString &status)
{
    QString path = QStringLiteral("/api/v1/users");
    QStringList q;
    if (!keyword.isEmpty())  q << "keyword=" + QUrl::toPercentEncoding(keyword);
    if (!role.isEmpty())     q << "role=" + QUrl::toPercentEncoding(role);
    if (!status.isEmpty())   q << "status=" + QUrl::toPercentEncoding(status);
    if (!q.isEmpty())        path += "?" + q.join('&');
    dispatch("users:list", Get, path, QJsonObject());
}

void RestApi::fetchManagers()
{
    dispatch("users:managers", Get, QStringLiteral("/api/v1/users/managers"), QJsonObject());
}

void RestApi::fetchUser(const QString &id)
{
    dispatch("users:get", Get,
             QStringLiteral("/api/v1/users/%1").arg(id), QJsonObject());
}

void RestApi::createUser(const QJsonObject &body)
{
    dispatch("users:create", Post, QStringLiteral("/api/v1/users"), body);
}

void RestApi::updateUser(const QString &id, const QJsonObject &body)
{
    dispatch("users:update", Put,
             QStringLiteral("/api/v1/users/%1").arg(id), body);
}

void RestApi::setUserRoles(const QString &id, const QJsonObject &body)
{
    dispatch("users:roles", Post,
             QStringLiteral("/api/v1/users/%1/roles").arg(id), body);
}

void RestApi::approveUser(const QString &id)
{
    dispatch("users:approve", Post,
             QStringLiteral("/api/v1/users/%1/approve").arg(id), QJsonObject());
}

void RestApi::enableUser(const QString &id)
{
    dispatch("users:enable", Post,
             QStringLiteral("/api/v1/users/%1/enable").arg(id), QJsonObject());
}

void RestApi::disableUser(const QString &id)
{
    dispatch("users:disable", Post,
             QStringLiteral("/api/v1/users/%1/disable").arg(id), QJsonObject());
}

void RestApi::deleteUser(const QString &id)
{
    dispatch("users:delete", Delete,
             QStringLiteral("/api/v1/users/%1").arg(id), QJsonObject());
}

void RestApi::grantPoints(const QString &account, int delta)
{
    QJsonObject b;
    b.insert("account", account);
    b.insert("delta", delta);
    dispatch("users:grant-points", Post,
             QStringLiteral("/api/v1/users/grant-points"), b);
}

// ================= roles / 权限 =================
void RestApi::fetchRoles()
{
    dispatch("roles:list", Get, QStringLiteral("/api/v1/roles"), QJsonObject());
}

void RestApi::createRole(const QJsonObject &body)
{
    dispatch("roles:create", Post, QStringLiteral("/api/v1/roles"), body);
}

void RestApi::updateRole(const QString &id, const QJsonObject &body)
{
    dispatch("roles:update", Put,
             QStringLiteral("/api/v1/roles/%1").arg(id), body);
}

void RestApi::setRolePermissions(const QString &id, const QJsonObject &body)
{
    dispatch("roles:permissions", Put,
             QStringLiteral("/api/v1/roles/%1/permissions").arg(id), body);
}

void RestApi::deleteRole(const QString &id)
{
    dispatch("roles:delete", Delete,
             QStringLiteral("/api/v1/roles/%1").arg(id), QJsonObject());
}

void RestApi::fetchPermissions()
{
    dispatch("permissions:list", Get, QStringLiteral("/api/v1/permissions"), QJsonObject());
}

void RestApi::fetchUserPermissions(const QString &id)
{
    dispatch("users:permissions", Get,
             QStringLiteral("/api/v1/users/%1/permissions").arg(id), QJsonObject());
}

// ================= mails / 邮箱 =================
void RestApi::sendMail(const QString &to, const QString &subject, const QString &body)
{
    QJsonObject b;
    b.insert("to", to);
    b.insert("subject", subject);
    b.insert("body", body);
    dispatch("mails:send", Post, QStringLiteral("/api/v1/mails/send"), b);
}

void RestApi::fetchMails(const QString &folder)
{
    QString p = QStringLiteral("/api/v1/mails");
    if (!folder.isEmpty())
        p += "?folder=" + QUrl::toPercentEncoding(folder);
    dispatch("mails:list", Get, p, QJsonObject());
}

void RestApi::fetchMailUnreadCount()
{
    dispatch("mails:unread-count", Get, QStringLiteral("/api/v1/mails/unread-count"), QJsonObject());
}

void RestApi::fetchMail(const QString &id)
{
    dispatch("mails:get", Get, QStringLiteral("/api/v1/mails/%1").arg(id), QJsonObject());
}

void RestApi::markMailRead(const QString &id)
{
    dispatch("mails:read", Put, QStringLiteral("/api/v1/mails/%1/read").arg(id), QJsonObject());
}

void RestApi::deleteMail(const QString &id)
{
    dispatch("mails:delete", Delete, QStringLiteral("/api/v1/mails/%1").arg(id), QJsonObject());
}

// ================= messages / 站内消息 =================
void RestApi::submitContact(const QString &name, const QString &contact,
                            const QString &subject, const QString &content)
{
    QJsonObject b;
    b.insert("name", name);
    b.insert("contact", contact);
    b.insert("subject", subject);
    b.insert("content", content);
    dispatch("contact:submit", Post, QStringLiteral("/api/v1/contact"), b);
}

void RestApi::fetchMessages()
{
    dispatch("messages:list", Get, QStringLiteral("/api/v1/messages"), QJsonObject());
}

void RestApi::fetchMessageUnreadCount()
{
    dispatch("messages:unread-count", Get, QStringLiteral("/api/v1/messages/unread-count"), QJsonObject());
}

void RestApi::fetchMessage(const QString &id)
{
    dispatch("messages:get", Get, QStringLiteral("/api/v1/messages/%1").arg(id), QJsonObject());
}

void RestApi::markMessageRead(const QString &id)
{
    dispatch("messages:read", Put, QStringLiteral("/api/v1/messages/%1/read").arg(id), QJsonObject());
}

void RestApi::deleteMessage(const QString &id)
{
    dispatch("messages:delete", Delete,
             QStringLiteral("/api/v1/messages/%1").arg(id), QJsonObject());
}

// ================= health / 健康检查 =================
void RestApi::health()
{
    dispatch("health", Get, QStringLiteral("/health"), QJsonObject());
}

// ================= system / 系统监控与动态服务 =================
void RestApi::fetchSysStats()
{
    dispatch("sys:stats", Get, QStringLiteral("/api/v1/sys/stats"), QJsonObject());
}

void RestApi::fetchSystemServices()
{
    dispatch("system:services", Get, QStringLiteral("/api/v1/system/services"), QJsonObject());
}

void RestApi::uploadService(const QString &name, const QString &description,
                            const QString &filename, const QString &cmd,
                            const QByteArray &fileContent)
{
    // 模拟 multipart：body 为文件内容，附加查询参数（api.html 约定）
    QString p = QStringLiteral("/api/v1/services");
    QStringList q;
    q << "name=" + QUrl::toPercentEncoding(name);
    if (!description.isEmpty()) q << "description=" + QUrl::toPercentEncoding(description);
    if (!filename.isEmpty())    q << "filename=" + QUrl::toPercentEncoding(filename);
    if (!cmd.isEmpty())         q << "cmd=" + QUrl::toPercentEncoding(cmd);
    p += "?" + q.join('&');

    QByteArray raw = fileContent;
    dispatch("services:upload", Post, p, QJsonObject(), nullptr, &raw);
}

void RestApi::fetchServices()
{
    dispatch("services:list", Get, QStringLiteral("/api/v1/services"), QJsonObject());
}

void RestApi::approveService(const QJsonObject &body)
{
    dispatch("services:approve", Post, QStringLiteral("/api/v1/services/approve"), body);
}

void RestApi::startService(const QString &id)
{
    dispatch("services:start", Post,
             QStringLiteral("/api/v1/services/%1/start").arg(id), QJsonObject());
}

void RestApi::stopService(const QString &id)
{
    dispatch("services:stop", Post,
             QStringLiteral("/api/v1/services/%1/stop").arg(id), QJsonObject());
}