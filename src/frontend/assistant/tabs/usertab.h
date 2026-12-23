#ifndef USERTAB_H
#define USERTAB_H

#include <QWidget>
#include <QString>
#include <QJsonObject>

class QLineEdit;
class QPushButton;
class QLabel;
class QStackedWidget;
class QPlainTextEdit;
class QTimer;
class PlatformInfo;
class AuthService;

// 用户 tab：在线版（短信验证码登录）与离线版（U-Key 激活）双模式。
// 在线版：调用服务端鉴权服务(AuthService)验证短信验证码，
//        得到 token 后维持会话心跳；若被其他终端挤下线则自动撤销授权并提示。
// 离线版：本地 U-Key 激活码校验。
// 登录/激活成功后调用 AuthManager 完成授权并绑定本台机器；
// 并展示当前机器的 Git 与 SSH 密钥状态。
// 授权状态由 MainWindow 监听，未授权时禁用其余功能 tab。
class UserTab : public QWidget
{
    Q_OBJECT

public:
    explicit UserTab(QWidget *parent = nullptr);
    ~UserTab() override;

private slots:
    void doLogin();
    void doLogout();
    void doSendSms();
    void onSmsSent(bool ok, const QString &mockCode);
    void onSmsCountdown();
    void onLoginSucceeded(const QString &account, const QString &token);
    void onLoginFailed(const QString &message);
    void onMeReceived(const QJsonObject &data);
    void onSessionInvalidated(const QString &message);
    void onSessionNetworkError(const QString &message);
    void onHeartbeat();

private:
    void buildCredentialPage();
    void buildProfilePage();
    void enterLoggedIn(const QString &principal);
    void startOnlineMode();
    void stopOnlineMode();
    void resetSmsCountdown();

    // 按版本计算持久化授权 key
    QString principalKey() const;
    QString principal() const;            // 从 QSettings 读取已存凭据
    bool hasStoredLogin() const;          // 是否存在已登录/已激活记录

    // 校验：在线版返回手机号，离线版返回激活码；失败返回空串
    QString validateCredential() const;
    QString machineFingerprint();
    QString runCommand(const QString &prog, const QStringList &args) const;

    // 凭据持久化 key 前缀（按版本区分，互不冲突）
    QString onlinePrincipalKey() const;
    QString offlinePrincipalKey() const;

    PlatformInfo *m_platform = nullptr;
    AuthService *m_auth = nullptr;
    QTimer *m_heartbeat = nullptr;
    QTimer *m_smsTimer = nullptr;         // 验证码 60s 倒计时
    int m_smsCountdown = 0;

    QStackedWidget *m_stack = nullptr;

    // 登录/激活页
    QLabel *m_credTitle = nullptr;        // 标题（登录 / 激活）
    QLineEdit *m_phoneEdit = nullptr;     // 在线：验证码登录手机号
    QLineEdit *m_smsEdit = nullptr;       // 在线：短信验证码
    QPushButton *m_smsBtn = nullptr;      // 在线：获取验证码
    QLineEdit *m_keyEdit = nullptr;       // 离线：U-Key 激活码
    QPushButton *m_actionBtn = nullptr;   // 登录 / 激活 按钮
    

    // 已授权页
    QLabel *m_accountLabel = nullptr;  // 我的资料：身份（账号/显示名）
    QLabel *m_announce = nullptr;      // 服务器公告栏，向用户展示提示信息
    QString m_currentUser;                // 当前登录用户名

    // 后端用户属性展示（/auth/me 返回），仅作只读展示不可编辑
    QLabel *m_pEmail = nullptr;        // 邮箱 email
    QLabel *m_pPhone = nullptr;        // 手机号 phone
    QLabel *m_pRole = nullptr;         // 全局角色 global_role
    QLabel *m_pAffiliation = nullptr;  // 所属单位 affiliation
    QLabel *m_pLevel = nullptr;        // 等级 main_level
    QLabel *m_pRank = nullptr;         // 段位 sub_rank
    QLabel *m_pPoints = nullptr;       // 积分 points
    QLabel *m_pStatus = nullptr;       // 状态 status
    QLabel *m_pCreated = nullptr;      // 创建时间 created_at
};

#endif // USERTAB_H