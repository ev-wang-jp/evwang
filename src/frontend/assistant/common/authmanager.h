#ifndef AUTHMANAGER_H
#define AUTHMANAGER_H

#include <QObject>
#include <QString>

// 授权管理器：在线版 / 离线版 双发布模式下的统一授权入口。
//
// 区分方式（编译期）：
//   - 在线版：目标编译定义 ASSISTANT_EDITION_ONLINE  → 手机号验证码登录
//   - 离线版：目标编译定义 ASSISTANT_EDITION_OFFLINE → U-Key 激活码激活
// 同一份源码，通过 CMake option 切换编译宏即可产出两种发布版本，
// 既保证逻辑一致，又避免维护两套代码。
//
// 授权状态集中在此单例中：
//   * 登录/激活是否成功
//   * 当前授权账户 / 激活码
//   * 绑定本机指纹
// 各功能 tab 的可用性由 MainWindow 监听 authorizationChanged 统一控制，
// 未授权时仅"用户"tab 可交互。
class AuthManager : public QObject
{
    Q_OBJECT

public:
    // 当前版本模式
    enum Edition {
        Online,   // 在线版：手机号验证码登录
        Offline   // 离线版：U-Key 激活
    };

    // 编译期确定的版本模式
    static Edition edition();

    static AuthManager *instance();

    // 是否已授权（登录成功 / 已激活）
    bool isAuthorized() const;

    // 当前授权标识：在线版=账号，离线版=激活码
    QString principal() const;
    // 授权绑定的本机指纹
    QString fingerprint() const;
    // 在线版会话 token（离线版为空）
    QString token() const;
    void setToken(const QString &token);

    // 标记授权成功（界面完成校验后调用）
    void authorize(const QString &principal, const QString &fp);
    // 撤销授权（退出登录 / 解除激活）
    void revoke();

    QString fingerprintKey() const;
    QString tokenKey() const;

    // 服务端基地址（在线版）
    QString serverBaseUrl() const;
    void setServerBaseUrl(const QString &url);

signals:
    // 授权状态变化；true=已授权，false=未授权
    void authorizationChanged(bool authorized);
    // 在线版被挤下线（同账号在其他终端登录）
    void sessionKicked(const QString &message);

private:
    explicit AuthManager(QObject *parent = nullptr);

    static AuthManager *s_self;

    mutable bool m_cachedAuthorized;
    QString m_principal;
    QString m_fingerprint;
    QString m_token;
};

#endif // AUTHMANAGER_H