#include "authmanager.h"

#include <QSettings>

AuthManager *AuthManager::s_self = nullptr;

AuthManager::Edition AuthManager::edition()
{
#ifdef ASSISTANT_EDITION_OFFLINE
    return Offline;
#else
    // 默认在线版
    return Online;
#endif
}

AuthManager *AuthManager::instance()
{
    if (!s_self)
        s_self = new AuthManager();
    return s_self;
}

AuthManager::AuthManager(QObject *parent)
    : QObject(parent)
    , m_cachedAuthorized(false)
{
    // 登录/激活状态仅保存在本次运行会话中，退出后不保留，
    // 因此启动时为未授权状态，需重新登录/激活。
}

QString AuthManager::fingerprintKey() const
{
    return QStringLiteral("auth/fingerprint");
}

QString AuthManager::tokenKey() const
{
    return QStringLiteral("auth/token");
}

QString AuthManager::serverBaseUrl() const
{
    QSettings s;
    QString v = s.value("auth/server/baseUrl").toString().trimmed();
    // 生产：Nginx(80) 反代到后端 127.0.0.1:8080，客户端统一走 80 端口。
    return v.isEmpty() ? QStringLiteral("http://evwang.top") : v;
}

void AuthManager::setServerBaseUrl(const QString &url)
{
    QSettings s;
    s.setValue("auth/server/baseUrl", url);
}

bool AuthManager::isAuthorized() const
{
    return m_cachedAuthorized;
}

QString AuthManager::principal() const
{
    return m_principal;
}

QString AuthManager::fingerprint() const
{
    return m_fingerprint;
}

QString AuthManager::token() const
{
    return m_token;
}

void AuthManager::setToken(const QString &token)
{
    // token 仅保存在本次运行会话中，退出后不保留
    m_token = token;
}

void AuthManager::authorize(const QString &principal, const QString &fp)
{
    m_principal = principal;
    m_fingerprint = fp;
    m_cachedAuthorized = true;

    // 登录/激活状态仅保存在本次运行会话中，退出后不保留，因此不写入持久化。

    emit authorizationChanged(true);
}

void AuthManager::revoke()
{
    m_cachedAuthorized = false;
    m_principal.clear();
    m_fingerprint.clear();
    m_token.clear();

    QSettings s;
    s.setValue("auth/authorized", false);
    s.remove(tokenKey());

    emit authorizationChanged(false);
}