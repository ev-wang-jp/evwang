#ifndef RESTAPI_H
#define RESTAPI_H

#include <QObject>
#include <QJsonObject>
#include <functional>

class QNetworkReply;
class QNetworkRequest;
class QByteArray;

// 标准后端统一 API 客户端，对齐 doc/api.html（EVANG · Developer API，12 模块）。
//
// 统一响应格式：{ code, message, data }
//   * code == 0 成功，data 为业务载荷（对象或数组）
//   * code != 0 失败，message 为错误描述
// 认证：Authorization: Bearer <access_token>（登录成功后通过 setToken 注入）。
// 基地址：复用 auth/server/baseUrl（QSettings），默认 http://127.0.0.1:8080。
//
// 请求全程异步、走 AppNetwork 全局 QNetworkAccessManager。所有方法的结果统一经
// 单个信号 apiResult(key, data, error) 回调，key 形如 "users:list"。
class RestApi : public QObject
{
    Q_OBJECT

public:
    static RestApi *instance();
    static QString baseUrl();            // 复用 auth/server/baseUrl
    void setToken(const QString &t);
    QString token() const;

    // ---- 底层 HTTP 核心（打开统一响应 {code,message,data}）----
    enum Method { Get, Post, Put, Delete };
    void request(Method method, const QString &path, const QJsonObject &body,
                 const std::function<void(int, const QString &, const QJsonObject &)> &cb);

    // ============ auth / 账号 ============
    void registerAccount(const QString &account, const QString &password,
                         const QString &displayName, const QString &phone,
                         const QString &smsCode);
    void fetchUsers(const QString &keyword = QString(), const QString &role = QString(),
                    const QString &status = QString());
    void fetchManagers();
    void fetchUser(const QString &id);
    void createUser(const QJsonObject &body);
    void updateUser(const QString &id, const QJsonObject &body);
    void setUserRoles(const QString &id, const QJsonObject &body);
    void approveUser(const QString &id);
    void enableUser(const QString &id);
    void disableUser(const QString &id);
    void deleteUser(const QString &id);
    void grantPoints(const QString &account, int delta);

    // ============ roles / 权限 ============
    void fetchRoles();
    void createRole(const QJsonObject &body);
    void updateRole(const QString &id, const QJsonObject &body);
    void setRolePermissions(const QString &id, const QJsonObject &body);
    void deleteRole(const QString &id);
    void fetchPermissions();
    void fetchUserPermissions(const QString &id);

    // ============ mails / 邮箱 ============
    void sendMail(const QString &to, const QString &subject, const QString &body);
    void fetchMails(const QString &folder = QString());
    void fetchMailUnreadCount();
    void fetchMail(const QString &id);
    void markMailRead(const QString &id);
    void deleteMail(const QString &id);

    // ============ messages / 站内消息 ============
    void submitContact(const QString &name, const QString &contact,
                       const QString &subject, const QString &content);
    void fetchMessages();
    void fetchMessageUnreadCount();
    void fetchMessage(const QString &id);
    void markMessageRead(const QString &id);
    void deleteMessage(const QString &id);

    // ============ health / 健康检查 ============
    void health();

    // ============ system / 系统监控与动态服务 ============
    void fetchSysStats();
    void fetchSystemServices();
    void uploadService(const QString &name, const QString &description,
                       const QString &filename, const QString &cmd,
                       const QByteArray &fileContent);
    void fetchServices();
    void approveService(const QJsonObject &body);
    void startService(const QString &id);
    void stopService(const QString &id);

signals:
    // 统一结果回调：key 形如 "users:list"；error 非空表示请求失败
    void apiResult(const QString &key, const QJsonObject &data, const QString &error);

private:
    explicit RestApi(QObject *parent = nullptr);

    void dispatch(const QString &key, Method method, const QString &path,
                  const QJsonObject &body,
                  QNetworkRequest *customReq = nullptr, const QByteArray *rawBody = nullptr);

    QString m_token;
};

#endif // RESTAPI_H