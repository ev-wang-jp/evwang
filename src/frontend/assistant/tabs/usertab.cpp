#include "usertab.h"

#include "../platform/platforminfo.h"
#include "../common/authmanager.h"
#include "../common/authservice.h"
#include "../common/liveapi.h"
#include "../common/restapi.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSettings>
#include <QCryptographicHash>
#include <QFrame>
#include <QSplitter>
#include <QScrollArea>
#include <QTimer>
#include <QMessageBox>
#include <QHash>

namespace {

// U-Key 激活码（离线版）：合法激活码集合，发布时可在此替换为受控校验逻辑
const QStringList kValidKeys = {
    "DRKWLH-6R3QX2-9ZT4BM-PN7SVD",
    "X9G2KB-4NW7R8-LQ5H3C-TA8MJY",
    "PQ6ZFE-2TK8X1-4YH7VN-JD3SCB",
};

} // namespace

UserTab::UserTab(QWidget *parent)
    : QWidget(parent)
    , m_platform(nullptr)
{
    m_platform = createPlatformInfo();

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 16, 20, 16);

    m_stack = new QStackedWidget();
    root->addWidget(m_stack, 1);

    buildCredentialPage();
    buildProfilePage();

    // 在线版：准备鉴权服务与心跳（离线版不启用）
    if (AuthManager::edition() == AuthManager::Online) {
        m_auth = new AuthService(this);
        connect(m_auth, &AuthService::loginSucceeded, this, &UserTab::onLoginSucceeded);
        connect(m_auth, &AuthService::loginFailed, this, &UserTab::onLoginFailed);
        connect(m_auth, &AuthService::smsSent, this, &UserTab::onSmsSent);
        connect(m_auth, &AuthService::meReceived, this, &UserTab::onMeReceived);
        connect(m_auth, &AuthService::sessionInvalidated, this, &UserTab::onSessionInvalidated);
        connect(m_auth, &AuthService::networkError, this, &UserTab::onSessionNetworkError);

        m_heartbeat = new QTimer(this);
        m_heartbeat->setInterval(60000); // 60s 心跳维持/检测在线
        connect(m_heartbeat, &QTimer::timeout, this, &UserTab::onHeartbeat);

        m_smsTimer = new QTimer(this);
        m_smsTimer->setInterval(1000); // 验证码 60s 倒计时
        connect(m_smsTimer, &QTimer::timeout, this, &UserTab::onSmsCountdown);
    }

    // 登录/激活状态不持久化，应用启动时始终回到“未授权”视图
    m_stack->setCurrentIndex(0);
}

UserTab::~UserTab()
{
    if (m_auth)
        m_auth->logout(AuthManager::instance()->token());
    delete m_platform;
}

QString UserTab::onlinePrincipalKey() const
{
    return QStringLiteral("auth/online/principal");
}

QString UserTab::offlinePrincipalKey() const
{
    return QStringLiteral("auth/offline/principal");
}

QString UserTab::principalKey() const
{
    return (AuthManager::edition() == AuthManager::Online)
            ? onlinePrincipalKey()
            : offlinePrincipalKey();
}

QString UserTab::principal() const
{
    QSettings s;
    return s.value(principalKey()).toString();
}

bool UserTab::hasStoredLogin() const
{
    return !principal().isEmpty();
}

QString UserTab::validateCredential() const
{
    if (AuthManager::edition() == AuthManager::Online) {
        // 在线版：仅短信验证码登录；真正鉴权由 AuthService 请求服务端完成
        const QString phone = m_phoneEdit ? m_phoneEdit->text().trimmed() : QString();
        const QString sms = m_smsEdit ? m_smsEdit->text().trimmed() : QString();
        if (phone.isEmpty() || sms.isEmpty())
            return QString();
        return phone;
    }

    // 离线版：U-Key 激活码校验（必须匹配合法激活码）
    const QString key = m_keyEdit->text().trimmed().toUpper();
    if (key.isEmpty() || !kValidKeys.contains(key))
        return QString();
    return key;
}

QString UserTab::machineFingerprint()
{
    QSettings s;
    const QString saved = s.value(AuthManager::instance()->fingerprintKey()).toString();
    if (!saved.isEmpty())
        return saved;

    // 首次生成：组合主机名 + 主板产品号 + 首张活动网卡 MAC → 哈希
    QString raw = m_platform->getSystemInfo().hostName;
    raw += '\n';
    raw += m_platform->getSystemInfo().motherboardProduct;
    const auto ifaces = m_platform->getNetworkAdapters();
    for (const auto &ad : ifaces) {
        if (ad.isUp && !ad.macAddress.isEmpty()) {
            raw += '\n' + ad.macAddress;
            break;
        }
    }
    const QString fp = QString::fromLatin1(
        QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha256).toHex());
    s.setValue(AuthManager::instance()->fingerprintKey(), fp);
    return fp;
}

void UserTab::buildCredentialPage()
{
    const bool online = (AuthManager::edition() == AuthManager::Online);

    auto *page = new QWidget();
    auto *outer = new QVBoxLayout(page);
    outer->setAlignment(Qt::AlignHCenter);

    // 卡片容器，视觉聚焦登录/激活表单
    auto *card = new QFrame();
    card->setObjectName("loginCard");
    card->setStyleSheet("QFrame#loginCard{background:#1a2027;border:1px solid #2a333d;"
                        "border-radius:8px;}");
    auto *cardTop = new QVBoxLayout(card);
    cardTop->setContentsMargins(28, 24, 28, 24);
    cardTop->setSpacing(14);

    m_credTitle = new QLabel(online ? "验证码登录，绑定本台机器" : "U-Key 激活，绑定本台机器");
    QFont hf = m_credTitle->font();
    hf.setPointSize(14);
    hf.setBold(true);
    m_credTitle->setFont(hf);
    m_credTitle->setStyleSheet("color:#e8eef5;");
    cardTop->addWidget(m_credTitle, 0, Qt::AlignHCenter);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(12);

    if (online) {
        // 仅短信验证码登录：手机号 + 验证码，无账号密码入口
        m_phoneEdit = new QLineEdit();
        m_phoneEdit->setPlaceholderText("手机号");
        m_phoneEdit->setFixedHeight(30);
        form->addRow("手机号:", m_phoneEdit);

        // 验证码输入 + 获取验证码按钮同一行
        auto *smsRow = new QWidget();
        auto *smsLay = new QHBoxLayout(smsRow);
        smsLay->setContentsMargins(0, 0, 0, 0);
        smsLay->setSpacing(8);
        m_smsEdit = new QLineEdit();
        m_smsEdit->setPlaceholderText("短信验证码");
        m_smsEdit->setFixedHeight(30);
        smsLay->addWidget(m_smsEdit, 1);
        m_smsBtn = new QPushButton("获取验证码");
        m_smsBtn->setFixedHeight(30);
        m_smsBtn->setCursor(Qt::PointingHandCursor);
        smsLay->addWidget(m_smsBtn);
        form->addRow("验证码:", smsRow);

        // 回车直接触发登录
        connect(m_phoneEdit, &QLineEdit::returnPressed, this, &UserTab::doLogin);
        connect(m_smsEdit, &QLineEdit::returnPressed, this, &UserTab::doLogin);
    } else {
        m_keyEdit = new QLineEdit();
        m_keyEdit->setPlaceholderText("请输入 U-Key 激活码");
        m_keyEdit->setFixedHeight(30);
        form->addRow("激活码:", m_keyEdit);
        connect(m_keyEdit, &QLineEdit::returnPressed, this, &UserTab::doLogin);
    }

    cardTop->addLayout(form);

    m_actionBtn = new QPushButton(online ? "登录并绑定本机" : "激活并绑定本机");
    m_actionBtn->setDefault(true);
    m_actionBtn->setFixedHeight(32);
    m_actionBtn->setCursor(Qt::PointingHandCursor);
    cardTop->addWidget(m_actionBtn);

    // 限制卡片最大宽度，居中显示，避免拉伸满屏
    card->setFixedWidth(380);

    outer->addStretch();
    outer->addWidget(card, 0, Qt::AlignHCenter);
    outer->addStretch();

    connect(m_actionBtn, &QPushButton::clicked, this, &UserTab::doLogin);
    if (online && m_smsBtn)
        connect(m_smsBtn, &QPushButton::clicked, this, &UserTab::doSendSms);

    m_stack->addWidget(page);
}

void UserTab::buildProfilePage()
{
    auto *page = new QWidget();
    auto *pageLay = new QVBoxLayout(page);
    pageLay->setContentsMargins(0, 0, 0, 0);

    // 内容可滚动，避免卡片多时下方被截断（尤其「我的资料」卡）
    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea{border:none;background:transparent;}");
    pageLay->addWidget(scroll);

    auto *inner = new QWidget();
    auto *outer = new QVBoxLayout(inner);
    outer->setContentsMargins(8, 8, 8, 8);
    outer->setSpacing(12);
    scroll->setWidget(inner);

    // —— 我的资料卡：顶部显示身份 + 退出按钮，下方为只读用户属性 ——
    auto *profileCard = new QFrame();
    profileCard->setObjectName("profileCard");
    profileCard->setStyleSheet("QFrame#profileCard{background:#1a2027;border:1px solid #2a333d;"
                               "border-radius:8px;}");
    auto *profileLay = new QVBoxLayout(profileCard);
    profileLay->setContentsMargins(20, 16, 20, 16);
    profileLay->setSpacing(10);

    // 顶部：我的资料 + 身份（账号/显示名）+ 退出按钮同一行
    auto *topRow = new QHBoxLayout();
    auto *pHead = new QLabel("我的资料");
    QFont phf = pHead->font();
    phf.setPointSize(13);
    phf.setBold(true);
    pHead->setFont(phf);
    pHead->setStyleSheet("color:#e8eef5;");
    topRow->addWidget(pHead);
    topRow->addSpacing(16);
    m_accountLabel = new QLabel();
    QFont af = m_accountLabel->font();
    af.setPointSize(13);
    af.setBold(true);
    m_accountLabel->setFont(af);
    m_accountLabel->setStyleSheet("color:#4a9eff;");
    topRow->addWidget(m_accountLabel);
    topRow->addStretch();
    auto *logoutBtn = new QPushButton(AuthManager::edition() == AuthManager::Online
                                          ? "退出登录" : "解除激活");
    logoutBtn->setCursor(Qt::PointingHandCursor);
    topRow->addWidget(logoutBtn);
    profileLay->addLayout(topRow);

    // 只读展示行：标题 + 值（值可选中复制）；col 为列偏移（0=左列，2=右列）
    auto makeP = [](QGridLayout *grid, int col, int row, const QString &title, QLabel *&val) {
        auto *t = new QLabel(title);
        t->setStyleSheet("color:#9aa7b5;font-size:13px;");
        grid->addWidget(t, row, col);
        val = new QLabel("—");
        val->setStyleSheet("color:#d0d8e0;font-size:13px;");
        val->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(val, row, col + 1);
    };

    auto *pGrid = new QGridLayout();
    pGrid->setHorizontalSpacing(120);
    pGrid->setVerticalSpacing(8);
    // 左列（0/1）与右列（2/3）
    makeP(pGrid, 0, 0, "邮箱",    m_pEmail);
    makeP(pGrid, 0, 1, "手机号",  m_pPhone);
    makeP(pGrid, 0, 2, "全局角色", m_pRole);
    makeP(pGrid, 0, 3, "所属单位", m_pAffiliation);
    makeP(pGrid, 2, 0, "等级",    m_pLevel);
    makeP(pGrid, 2, 1, "段位",    m_pRank);
    makeP(pGrid, 2, 2, "积分",    m_pPoints);
    makeP(pGrid, 2, 3, "状态",    m_pStatus);
    makeP(pGrid, 2, 4, "创建时间", m_pCreated);
    profileLay->addLayout(pGrid);

    outer->addWidget(profileCard, 1);    // 上：我的资料（身份在此显示）

    // —— 服务器公告栏：向用户展示系统/维护/通知等提示信息 ——
    auto *annCard = new QFrame();
    annCard->setObjectName("announceCard");
    annCard->setStyleSheet("QFrame#announceCard{background:#20272f;border:1px solid #3a6ea5;"
                           "border-left:3px solid #4a9eff;border-radius:8px;}");
    auto *annLay = new QVBoxLayout(annCard);
    annLay->setContentsMargins(20, 14, 20, 14);
    annLay->setSpacing(8);

    auto *annHead = new QLabel("服务器公告");
    QFont anhf = annHead->font();
    anhf.setPointSize(13);
    anhf.setBold(true);
    annHead->setFont(anhf);
    annHead->setStyleSheet("color:#e8eef5;");
    annLay->addWidget(annHead);

    m_announce = new QLabel();
    m_announce->setWordWrap(true);
    m_announce->setAlignment(Qt::AlignTop | Qt::AlignLeft);   // 靠上对齐，避免居中
    m_announce->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_announce->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred); // 不纵向拉伸
    m_announce->setStyleSheet("color:#c7d3e0;font-size:13px;");
    m_announce->setText(
        "欢迎使用 Evang 助手。\n"
        "• 请保持软件为最新版本，以便体验最新功能与安全修复。\n"
        "• 使用自己的账号登录，不要泄露短信验证码与激活码。\n"
        "• 遭遇异常或需要帮助，请联系管理员。"
    );
    annLay->addWidget(m_announce, 0, Qt::AlignTop);
    annLay->addStretch(1);              // 内容始终靠上，多余空间留在卡片底部

    outer->addWidget(annCard, 3);       // 下：服务器公告（与我的资料高度比例约 1:3）

    connect(logoutBtn, &QPushButton::clicked, this, &UserTab::doLogout);

    m_stack->addWidget(page);
}

void UserTab::doLogin()
{
    const QString ok = validateCredential();
    if (ok.isEmpty())
        return;

    if (AuthManager::edition() == AuthManager::Online) {
        // 在线版：短信验证码登录，异步请求服务端鉴权，结果回调 onLoginSucceeded / onLoginFailed
        m_actionBtn->setEnabled(false);
        m_auth->login(m_phoneEdit->text().trimmed(),
                      m_smsEdit->text().trimmed());
        return;
    }

    // 离线版：本地激活码校验通过，直接授权
    enterLoggedIn(ok);
}

void UserTab::onLoginSucceeded(const QString &account, const QString &token)
{
    // 保存会话 token，持久化凭据，进入已授权视图并启动心跳
    AuthManager::instance()->setToken(token);
    AuthManager::instance()->setServerBaseUrl(AuthService::baseUrl());
    m_auth->setToken(token);
    LiveService::instance()->setToken(token);
    RestApi::instance()->setToken(token);
    startOnlineMode();
    enterLoggedIn(account);

    // 拉取后端用户资料（/auth/me，含角色/段位/积分/邮箱等）展示到“我的资料”区
    m_auth->fetchMe(token);
}

void UserTab::onLoginFailed(const QString &)
{
    m_actionBtn->setEnabled(true);
}

void UserTab::onMeReceived(const QJsonObject &data)
{
    // /auth/me 返回 { id, account, display_name, email, phone, global_role,
    //  affiliation, main_level, sub_rank, points, status, created_at, ... }
    const auto str = [&data](const QString &key) {
        return data.value(key).toString().trimmed();
    };

    // 把后端枚举/数值翻译为可读中文
    const auto roleLabel = [](const QString &r) -> QString {
        if (r == "super_admin") return "超级管理员";
        if (r == "admin")       return "管理员";
        if (r == "normal")      return "普通用户";
        return r.isEmpty() ? QStringLiteral("—") : r;
    };
    const auto affiliationLabel = [](const QString &a) -> QString {
        if (a == "internal") return "内部在职";
        if (a == "external") return "外部访客";
        return a.isEmpty() ? QStringLiteral("—") : a;
    };
    // 等级：董事长只在“等级”体现；“6”为空时若为超级管理员则按董事长兜底显示
    const auto levelLabel = [](const QString &lv, bool isBoss) -> QString {
        static const QHash<QString, QString> m = {
            {"6", "董事长"}, {"5", "CEO/CTO"}, {"4", "部门经理"},
            {"3", "组长"}, {"2", "员工"}, {"1", "实习生"}, {"0", "外部人员"}
        };
        if (!m.contains(lv))
            return isBoss ? QStringLiteral("董事长") : QStringLiteral("—");
        return m.value(lv);
    };
    const auto rankLabel = [](const QString &rk) -> QString {
        if (rk.isEmpty()) return QStringLiteral("—");
        return QStringLiteral("-%1").arg(rk);
    };
    const auto statusLabel = [](const QString &st) -> QString {
        if (st == "enabled")  return "已启用";
        if (st == "pending")  return "待审核";
        if (st == "disabled") return "已停用";
        return st.isEmpty() ? QStringLiteral("—") : st;
    };

    const QString globalRole = str("global_role");
    if (m_pEmail)       m_pEmail->setText(str("email").isEmpty() ? QStringLiteral("—") : str("email"));
    if (m_pPhone)       m_pPhone->setText(str("phone").isEmpty() ? QStringLiteral("—") : str("phone"));
    if (m_pRole)        m_pRole->setText(roleLabel(globalRole));
    if (m_pAffiliation) m_pAffiliation->setText(affiliationLabel(str("affiliation")));
    if (m_pLevel)       m_pLevel->setText(levelLabel(str("main_level"), globalRole == "super_admin"));
    if (m_pRank)        m_pRank->setText(rankLabel(str("sub_rank")));
    if (m_pPoints)      m_pPoints->setText(data.value("points").toVariant().toString());
    if (m_pStatus)      m_pStatus->setText(statusLabel(str("status")));
    if (m_pCreated)     m_pCreated->setText(str("created_at").isEmpty() ? QStringLiteral("—") : str("created_at"));
}

void UserTab::doSendSms()
{
    if (!m_auth)
        return;
    const QString phone = m_phoneEdit ? m_phoneEdit->text().trimmed() : QString();
    if (phone.isEmpty())
        return;
    // 点击后立即进入 60s 倒计时，期间禁止重复获取
    m_smsBtn->setEnabled(false);
    m_smsCountdown = 60;
    m_smsBtn->setText(QStringLiteral("%1s").arg(m_smsCountdown));
    if (m_smsTimer)
        m_smsTimer->start();
    m_auth->sendSms(phone, QStringLiteral("login"));
}

void UserTab::onSmsSent(bool ok, const QString &mockCode)
{
    if (!ok) {
        // 发送失败：终止倒计时，允许立即重试
        resetSmsCountdown();
        return;
    }
    if (!mockCode.isEmpty() && m_smsEdit)
        m_smsEdit->setText(mockCode);
}

void UserTab::onSmsCountdown()
{
    if (--m_smsCountdown <= 0) {
        resetSmsCountdown();
        return;
    }
    if (m_smsBtn)
        m_smsBtn->setText(QStringLiteral("%1s").arg(m_smsCountdown));
}

void UserTab::resetSmsCountdown()
{
    if (m_smsTimer)
        m_smsTimer->stop();
    m_smsCountdown = 0;
    if (m_smsBtn) {
        m_smsBtn->setEnabled(true);
        m_smsBtn->setText(QStringLiteral("获取验证码"));
    }
}

void UserTab::onSessionInvalidated(const QString &message)
{
    // 心跳发现 token 失效 → 被挤下线：撤销授权并回到登录页
    stopOnlineMode();
    AuthManager::instance()->revoke();
    if (m_actionBtn)
        m_actionBtn->setEnabled(true);
    m_stack->setCurrentIndex(0);
    QMessageBox::warning(this, "登录失效", message);
}

void UserTab::onSessionNetworkError(const QString &message)
{
    if (!AuthManager::instance()->isAuthorized()) {
        QMessageBox::warning(this, QStringLiteral("请求失败"),
            message.isEmpty() ? QStringLiteral("网络错误，请检查服务地址或网络连接。") : message);
    }
}

void UserTab::onHeartbeat()
{
    if (AuthManager::instance()->isAuthorized())
        m_auth->verifySession(AuthManager::instance()->token());
}

void UserTab::startOnlineMode()
{
    if (m_heartbeat)
        m_heartbeat->start();
}

void UserTab::stopOnlineMode()
{
    if (m_heartbeat)
        m_heartbeat->stop();
}

void UserTab::doLogout()
{
    // 通知服务端注销会话（在线版）
    if (m_auth)
        m_auth->logout(AuthManager::instance()->token());

    // 退出/解绑：撤销授权，清空已存凭据
    stopOnlineMode();
    QSettings s;
    s.remove(principalKey());
    AuthManager::instance()->revoke();

    if (m_phoneEdit) m_phoneEdit->clear();
    if (m_smsEdit)  m_smsEdit->clear();
    if (m_smsBtn)   resetSmsCountdown();
    if (m_keyEdit)  m_keyEdit->clear();
    if (m_actionBtn) m_actionBtn->setEnabled(true);

    m_stack->setCurrentIndex(0);
}

void UserTab::enterLoggedIn(const QString &principal)
{
    const QString fp = machineFingerprint();

    // 通过授权管理器登记授权（其内部完成持久化并广播授权状态）
    AuthManager::instance()->authorize(principal, fp);

    m_currentUser = principal;
    m_accountLabel->setText(principal);
    m_stack->setCurrentIndex(1);
}