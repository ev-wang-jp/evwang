#include "authservice.h"

#include "appnetwork.h"

#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSettings>
#include <QDebug>
#include <QSslError>
#include <QTimer>

namespace {
const char *kSmsPath    = "/api/v1/sms/send";
const char *kLoginPath  = "/api/v1/auth/login";
const char *kRefreshPath = "/api/v1/auth/refresh";
const char *kLogoutPath = "/api/v1/auth/logout";
const char *kMePath     = "/api/v1/auth/me";
const char *kPassPath   = "/api/v1/auth/password";
} // namespace

AuthService::AuthService(QObject *parent)
    : QObject(parent)
{
}

QString AuthService::baseUrl()
{
    QSettings s;
    QString v = s.value("auth/server/baseUrl").toString().trimmed();
    if (v.isEmpty()) v = QStringLiteral("http://evwang.top");
    return v;
}

void AuthService::setBaseUrl(const QString &url)
{
    QSettings s;
    s.setValue("auth/server/baseUrl", url);
}

QString AuthService::authToken() const
{
    return m_token;
}

void AuthService::setToken(const QString &token)
{
    m_token = token;
}

QByteArray AuthService::loginPayload(const QString &phone, const QString &smsCode) const
{
    // 仅短信验证码登录
    QJsonObject obj;
    obj.insert("mode", QStringLiteral("sms"));
    obj.insert("phone", phone);
    obj.insert("sms_code", smsCode);
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

// 统一响应解析：成功返回 data 对象，失败返回空对象并把错误写入 message。
// 判定：code == 0 或 HTTP 2xx 均视为成功（兼容两种后端实现）。
static QJsonObject parseResponse(const QByteArray &raw, int status, int &code,
                                 QString &message, QString *dataKey = nullptr)
{
    code = -1;
    message.clear();
    QJsonObject obj = QJsonDocument::fromJson(raw).object();
    if (obj.isEmpty()) {
        // 非 JSON 响应：视 HTTP 状态码为成功与否的依据
        code = (status >= 200 && status < 300) ? 0 : status;
        return QJsonObject();
    }
    if (obj.contains("code"))
        code = obj.value("code").toInt();
    else
        code = (status >= 200 && status < 300) ? 0 : status;
    message = obj.value("message").toString();
    if (dataKey && obj.contains(*dataKey))
        return obj.value(*dataKey).toObject();
    if (obj.contains("data") && obj.value("data").isObject())
        return obj.value("data").toObject();
    return obj;
}

void AuthService::sendSms(const QString &phone, const QString &scene)
{
    QJsonObject body;
    body.insert("phone", phone);
    body.insert("scene", scene.isEmpty() ? QStringLiteral("login") : scene);
    const QUrl url(baseUrl() + QString::fromLatin1(kSmsPath));
    QNetworkRequest req(url);
    req.setRawHeader("Content-Type", "application/json");

    qDebug() << "[AuthService::sendSms] POST" << url.toString();
    qDebug() << "[AuthService::sendSms] body =" << QJsonDocument(body).toJson(QJsonDocument::Compact);

    QNetworkReply *reply = AppNetwork::instance()->post(req,
        QJsonDocument(body).toJson(QJsonDocument::Compact));

    QTimer::singleShot(15000, reply, [reply]() {
        if (!reply->isFinished()) {
            qDebug() << "[AuthService::sendSms] TIMEOUT - aborting";
            reply->abort();
        }
    });

    connect(reply, &QNetworkReply::redirected, reply,
        [](const QUrl &u) { qDebug() << "[AuthService::sendSms] redirected ->" << u; });
    connect(reply, &QNetworkReply::sslErrors, reply,
        [reply](const QList<QSslError> &errs) {
            qDebug() << "[AuthService::sendSms] sslErrors:" << errs;
            reply->ignoreSslErrors();
        });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netErr = reply->error();

        qDebug() << "[AuthService::sendSms] FINISHED status=" << status
                 << "netErr=" << netErr << "errStr=" << reply->errorString()
                 << "dataSize=" << data.size();

        reply->deleteLater();

        if (status == 0 && netErr != QNetworkReply::NoError) {
            emit smsSent(false, QString());
            emit networkError(reply->errorString());
            return;
        }
        int code; QString msg;
        QJsonObject obj = parseResponse(data, status, code, msg);
        if (code == 0)
            emit smsSent(true, obj.value("mock_code").toString());
        else {
            emit smsSent(false, QString());
            emit networkError(msg.isEmpty() ? QStringLiteral("服务返回错误") : msg);
        }
    });
}

void AuthService::login(const QString &phone, const QString &smsCode)
{
    const QUrl url(baseUrl() + QString::fromLatin1(kLoginPath));
    QNetworkRequest req(url);
    req.setRawHeader("Content-Type", "application/json");
    req.setTransferTimeout(15000);

    QNetworkReply *reply = AppNetwork::instance()->post(
        req, loginPayload(phone, smsCode));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();

        int code; QString msg;
        QJsonObject obj = parseResponse(data, status, code, msg);
        if (code == 0) {
            // 标准后端以 data.access_token 返回会话令牌
            QString token = obj.value("access_token").toString();
            if (token.isEmpty())
                token = obj.value("token").toString();
            if (token.isEmpty()) {
                emit loginFailed(msg.isEmpty() ? QStringLiteral("登录响应缺少 token") : msg);
                return;
            }
            m_token = token;
            // 后端把账号信息放在 data.user 内（account / display_name），
            // 优先展示显示名，其次账号，避免顶部显示成响应里的 "ok"。
            QString account;
            const QJsonObject user = obj.value("user").toObject();
            const QString disp = user.value("display_name").toString();
            account = !disp.isEmpty() ? disp
                                      : user.value("account").toString();
            if (account.isEmpty())
                account = obj.value("account").toString();
            emit loginSucceeded(account.isEmpty() ? msg : account, token);
        } else {
            emit loginFailed(msg.isEmpty()
                                 ? QStringLiteral("登录失败(%1)").arg(code) : msg);
        }
    });
}

void AuthService::refreshSession(const QString &refreshToken)
{
    if (refreshToken.isEmpty()) {
        emit sessionInvalidated(QStringLiteral("缺少 refresh token"));
        return;
    }
    QJsonObject body;
    body.insert("refresh_token", refreshToken);
    const QUrl url(baseUrl() + QString::fromLatin1(kRefreshPath));
    QNetworkRequest req(url);
    req.setRawHeader("Content-Type", "application/json");
    req.setTransferTimeout(15000);

    QNetworkReply *reply = AppNetwork::instance()->post(req,
        QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();

        int code; QString msg;
        QJsonObject obj = parseResponse(data, status, code, msg);
        if (code == 0) {
            QString token = obj.value("access_token").toString();
            if (token.isEmpty())
                token = obj.value("token").toString();
            if (!token.isEmpty()) {
                m_token = token;
                emit sessionValid();
                return;
            }
        }
        emit sessionInvalidated(msg.isEmpty() ? QStringLiteral("刷新令牌失败") : msg);
    });
}

void AuthService::verifySession(const QString &token)
{
    if (token.isEmpty()) {
        emit sessionInvalidated(QStringLiteral("未登录"));
        return;
    }
    const QUrl url(baseUrl() + QString::fromLatin1(kMePath));
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    req.setTransferTimeout(15000);

    QNetworkReply *reply = AppNetwork::instance()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString err;
        if (reply->error() != QNetworkReply::NoError)
            err = reply->errorString();
        reply->deleteLater();

        int code; QString msg;
        QJsonObject obj = parseResponse(data, status, code, msg);
        if (code == 0)
            emit sessionValid();
        else if (code == 401 || status == 401)
            emit sessionInvalidated(msg.isEmpty()
                ? QStringLiteral("会话已失效，可能已在其他设备登录") : msg);
        else
            emit networkError(err.isEmpty()
                ? QStringLiteral("无法连接鉴权服务") : err);
    });
}

void AuthService::fetchMe(const QString &token)
{
    if (token.isEmpty()) {
        emit networkError(QStringLiteral("未登录"));
        return;
    }
    const QUrl url(baseUrl() + QString::fromLatin1(kMePath));
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    req.setTransferTimeout(15000);

    QNetworkReply *reply = AppNetwork::instance()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();

        int code; QString msg;
        QJsonObject obj = parseResponse(data, status, code, msg);
        if (code == 0)
            emit meReceived(obj);
        else if (status == 401)
            emit sessionInvalidated(msg.isEmpty() ? QStringLiteral("会话已失效") : msg);
        else
            emit networkError(msg.isEmpty() ? QStringLiteral("获取用户信息失败") : msg);
    });
}

void AuthService::changePassword(const QString &oldPassword, const QString &newPassword,
                                 const QString &token)
{
    const QString tk = token.isEmpty() ? m_token : token;
    QJsonObject body;
    body.insert("old_password", oldPassword);
    body.insert("new_password", newPassword);
    const QUrl url(baseUrl() + QString::fromLatin1(kPassPath));
    QNetworkRequest req(url);
    req.setRawHeader("Content-Type", "application/json");
    if (!tk.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + tk).toUtf8());
    req.setTransferTimeout(15000);

    QNetworkReply *reply = AppNetwork::instance()->post(req,
        QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();

        int code; QString msg;
        parseResponse(data, status, code, msg);
        if (code == 0)
            emit passwordChanged();
        else
            emit passwordFailed(msg.isEmpty() ? QStringLiteral("修改密码失败") : msg);
    });
}

void AuthService::logout(const QString &token)
{
    if (token.isEmpty())
        return;
    const QUrl url(baseUrl() + QString::fromLatin1(kLogoutPath));
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    req.setRawHeader("Content-Type", "application/json");
    req.setTransferTimeout(15000);

    QNetworkReply *reply = AppNetwork::instance()->post(req, QByteArray("{}"));
    connect(reply, &QNetworkReply::finished, this, [reply]() {
        reply->deleteLater();
    });
}