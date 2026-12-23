#ifndef AUTHSERVICE_H
#define AUTHSERVICE_H

#include <QObject>
#include <QString>

class QNetworkReply;

// 服务端鉴权服务封装（在线版），对齐 doc/api.html 的标准认证模块。
//
// 统一响应格式：{ code, message, data }
//   * code == 0  表示成功，data 为业务载荷
//   * code != 0  表示业务失败，message 为错误描述
// 鉴权通过 Authorization: Bearer <access_token> 携带。
//
// 接口约定（对应 api.html auth / system 模块）：
//   POST /api/v1/sms/send      发送短信验证码（打桩：返回 data.mock_code 即有效码）
//   POST /api/v1/auth/login    登录：{mode:sms,phone,sms_code} → data.access_token
//   POST /api/v1/auth/refresh  用 refresh token 换取新的 access token
//   POST /api/v1/auth/logout   注销当前会话
//   GET  /api/v1/auth/me       获取当前登录用户信息（兼作心跳/会话有效性探测）
//   POST /api/v1/auth/password 修改当前用户密码 {old_password,new_password}
//
// 设计：所有请求走 AppNetwork 全局 QNetworkAccessManager（复用连接池/代理/TLS）。
// 接口为异步，调用方连接对应 signal 接收结果。
class AuthService : public QObject
{
    Q_OBJECT

public:
    explicit AuthService(QObject *parent = nullptr);

    // 服务器地址（默认占位，发布前在接入层配置；无则提示未配置）
    static QString baseUrl();
    static void setBaseUrl(const QString &url);

    // 发起登录；仅短信验证码登录（手机号 + 验证码）。成功/失败通过信号回传
    void login(const QString &phone, const QString &smsCode);
    // 发送短信验证码（登录/注册场景）；打桩后端返回 data.mock_code
    void sendSms(const QString &phone, const QString &scene = QStringLiteral("login"));
    // 用 refresh token 换取新 access token
    void refreshSession(const QString &refreshToken);
    // 校验当前 token 是否仍有效（心跳，等价调用 /auth/me）
    void verifySession(const QString &token);
    // 获取当前登录用户信息（含 affiliation / main_level / global_role / status 等）
    void fetchMe(const QString &token);
    // 修改当前登录用户密码
    void changePassword(const QString &oldPassword, const QString &newPassword,
                        const QString &token = QString());
    // 退出登录：通知服务端使当前会话失效
    void logout(const QString &token);

    // 登录请求体（子类/接入层可覆写以适配真实 API 字段）
    virtual QByteArray loginPayload(const QString &phone, const QString &smsCode) const;
    QString authToken() const;

public slots:
    void setToken(const QString &token);

signals:
    // 登录结果
    void loginSucceeded(const QString &account, const QString &token);
    void loginFailed(const QString &message);
    // 会话校验结果（心跳）
    void sessionValid();
    void sessionInvalidated(const QString &message);   // 已失效 / 被挤下线
    // 用户信息（/auth/me）
    void meReceived(const QJsonObject &data);
    // 验证码发送结果：ok 是否发送成功；mockCode 仅在打桩模式返回明文，真实模式为空
    void smsSent(bool ok, const QString &mockCode);
    // 密码修改结果
    void passwordChanged();
    void passwordFailed(const QString &message);
    // 通用网络错误
    void networkError(const QString &message);

protected:
    QString m_token;
};

#endif // AUTHSERVICE_H