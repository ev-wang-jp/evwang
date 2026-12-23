#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "platform/platforminfo.h"
#include "screenshotwidget.h"
#include "tabs/systemtab.h"
#include "tabs/remotectrltab.h"
#include "tabs/remotetransfertab.h"
#include "tabs/softanalyzetab.h"
#include "tabs/toolstab.h"
#include "tabs/filetab.h"
#include "tabs/stocktab.h"
#include "tabs/aitab.h"
#include "tabs/languagetab.h"
#include "tabs/hackertab.h"
#include "tabs/chattab.h"
#include "tabs/leaguetab.h"
#include "tabs/squadtab.h"
#include "tabs/lol/lolpanel.h"
#include "tabs/usertab.h"
#include "common/authmanager.h"
#include "common/appnetwork.h"
#include "common/appsettings.h"

#include <QLabel>
#include <QTimer>
#include <QScreen>
#include <QGuiApplication>
#include <QVBoxLayout>
#include <QApplication>
#include <QClipboard>
#include <QStyle>
#include <QFont>
#include <QPainter>
#include <QPixmap>
#include <QDebug>
#include <QWidget>
#include <QStackedWidget>
#include <QPushButton>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QRadioButton>
#include <QListWidget>
#include <QSplitter>
#include <QFileDialog>
#include <QSettings>
#include <QFrame>
#include <QStringList>
#include <functional>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_trayIcon(nullptr)
    , m_trayMenu(nullptr)
    , m_tabWidget(nullptr)
    , m_platform(nullptr)
{
    // 放大默认字体，保证各页面（含子页、左侧导航）可读
    QFont base = qApp->font();
    base.setPointSizeF(11.5);
    qApp->setFont(base);

    ui->setupUi(this);

    ui->menubar->setVisible(false);
    ui->statusbar->setVisible(false);

    QScreen *screen = QGuiApplication::primaryScreen();
    if (screen) {
        QRect screenGeometry = screen->availableGeometry();
        int w = screenGeometry.width() * 8 / 10;
        int h = screenGeometry.height() * 8 / 10;
        setFixedSize(w, h);
        int x = (screenGeometry.width() - w) / 2;
        int y = (screenGeometry.height() - h) / 2;
        move(x, y);
    }

    m_platform = createPlatformInfo();

    createTabs();
    createTrayIcon();
    registerHotkeys();

    connect(QApplication::clipboard(), &QClipboard::dataChanged,
            this, &MainWindow::onClipboardChanged);
    m_clipHistory << QApplication::clipboard()->text();

#ifdef Q_OS_WIN
    qApp->installNativeEventFilter(this);
#endif

    // 在事件循环完全退出之前完成清理，避免析构阶段触碰已停止的 Windows 系统资源（托盘/网络）导致挂起
    connect(qApp, &QCoreApplication::aboutToQuit, this, &MainWindow::performCleanup);
}

MainWindow::~MainWindow()
{
    performCleanup();

    // 先销毁 UI（会一并销毁内部 tab / 控件），再销毁共享平台对象，
    // 避免 tab 析构时访问已释放的 m_platform
    delete ui;
    delete m_platform;
    m_tabWidget = nullptr;
}

void MainWindow::performCleanup()
{
    // 必须先隐藏并从系统托盘移除图标，然后从 QObject 子树中删除，
    // 否则 MainWindow 基类析构时会把 m_trayIcon 放到 children 列表最后批量销毁，
    // 而此刻事件循环已停止，Windows 通知区回调指针失效 -> 退出崩溃(exit code 3)
    if (m_trayIcon) {
        m_trayIcon->hide();
        m_trayIcon->disconnect();
        delete m_trayIcon;          // 从 parent 的 children 中移除，基类不再二次销毁
        m_trayIcon = nullptr;
        if (m_trayMenu) {
            delete m_trayMenu;
            m_trayMenu = nullptr;
        }
    }

    unregisterHotkeys();

#ifdef Q_OS_WIN
    qApp->removeNativeEventFilter(this);
#endif

    // 关闭并彻底销毁残留截图窗口。
    // 这些是无父顶层窗口 + WA_DeleteOnClose，事件循环停止后 close() 不会自动删除，
    // 若不手动删除，QApplication 析构清理顶层窗口时可能在 Windows 线程上挂起。
    for (QPointer<ScreenshotWidget> &w : m_screenshotWidgets) {
        if (w) {
            w->disconnect();        // 断开捕获 this 的 lambda，避免析构后回调
            w->close();
            w->deleteLater();
        }
    }
    m_screenshotWidgets.clear();
    // 事件循环仍在运行（aboutToQuit 阶段），立即冲刷 delete 队列，确保顶层窗口先行销毁
    qApp->sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // 优先终止持有 QProcess 的远程会话：让其在摘除 UI 子树之前停止进程，
    // 避免 sendPostedEvents 递归析构整棵 tab 树时，RemoteXxxTab 析构中的
    // waitForFinished() 进入嵌套事件循环，重入删除仍在销毁中的控件 -> 退出崩溃。
    for (RemoteSession &s : m_sessions) {
        if (s.ctrl) s.ctrl->shutdown();
        if (s.transfer) s.transfer->shutdown();
    }
    m_sessions.clear();

    // 后台预热阶段构建、尚未挂载进占位页里的 tab 是无父级顶层窗口，不随 UI 子树
    // 销毁（空栈页 addWidget(m_tabReal[i]) 之前从未执行），其内部的 QTimer 等活动
    // 资源会存活到进程结束，在网络线程停止后才被倒序遍历到 -> 退出异常的来源之一。
    // 已挂载的页面此刻仍有父级(占位页/内部 QStackedWidget)，交由下方整棵 UI 子树
    // 统一销毁，这里只同步清理未挂载的顶层窗口并立即 deleteLater 释放。
    for (int i = 0; i < m_tabReal.size(); ++i) {
        QWidget *w = m_tabReal.value(i);
        m_tabReal[i] = nullptr;     // 退出后成员不得再引用已释放对象
        if (w && !w->parentWidget())
            w->deleteLater();
    }

    // ★ 关键：delete ui 只释放 Ui::MainWindow 结构体，centralwidget->tabWidget->各 tab
    //   这棵 UI 子树仍挂在 MainWindow 的 children 里，要到 QObject 基类析构（事件循环
    //   已停止）时才递归删除，这在 Windows 上正是退出挂起/异常的根源。
    //   故在此(事件循环仍存活)主动摘掉并销毁整棵 UI 子树，让基类析构时无残留可清。
    if (QWidget *cw = takeCentralWidget())
        cw->deleteLater();
    if (m_tabWidget)
        m_tabWidget = nullptr;
    // 冲刷整个待删除队列：先把未挂载 tab、截图窗口、UI 子树全部销毁干净。
    // 之后才允许销毁全局 QNetworkAccessManager —— 它是人人共享的最后一块网络资源，
    // 必须等所有网络使用者(各页面)都消亡后再关，避免半路析构触发悬垂请求回调。
    qApp->sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // 最后：一切页面（挂载 + 未挂载）均已在事件循环存活阶段销毁，此刻显式销毁
    // 全局共享的 QNetworkAccessManager。若不这样做，它会拖到进程静态析构阶段
    // （QApplication 已销毁、事件循环已停止）才释放，内部网络线程被强制终止，
    // 直接触发退出崩溃(exit code 3)。shutdown 为幂等操作，MainWindow 析构时再次
    // 调用也无副作用。
    AppNetwork::shutdown();
}

// 授权门控：authorized=true 时启用全部功能 tab，false 时仅保留"用户"tab 可用
void MainWindow::applyAuthorization(bool authorized)
{
    if (!m_tabWidget)
        return;
    for (int idx : m_gatedTabs)
        m_tabWidget->setTabEnabled(idx, authorized);
    // 未授权时强制切回"用户"tab
    if (!authorized)
        m_tabWidget->setCurrentIndex(0);
    // 授权通过后启动后台预构建，平滑后续页面切换
    if (authorized)
        startTabPrewarm();
}

void MainWindow::createTabs()
{
    m_tabWidget = new QTabWidget(ui->centralwidget);
    m_tabWidget->setTabPosition(QTabWidget::North);
    m_tabWidget->tabBar()->setObjectName("mainTabBar");
    m_tabWidget->setStyleSheet(
        "#mainTabBar::tab{background:transparent;padding:9px 33px;font-size:15px;color:#c8d0da;}"
        "#mainTabBar::tab:hover{background:#1c2229;}"
        "#mainTabBar::tab:selected{color:#ffffff;font-weight:bold;"
        "border-bottom:3px solid #4a9eff;}"
        "QTabWidget::pane{border:1px solid #232a33;background:#14181d;}");

    // 惰性工厂：根层 tab 全部延迟到首次切换时才真正实例化。
    // 启动仅创建「用户」首页，明显降低一次性实例化约 17 个页面带来的内存峰值，
    // 规避低内存环境下启动反复闪退（Out of memory / 未知崩溃）。
    // 授权通过后再于后台逐页预构建（见 startTabPrewarm），消除各页面首次切换的打顿。
    m_factories.push_back({"用户", [this]() { return new UserTab(); }});
    m_factories.push_back({"系统", [this]() { return new SystemTab(m_platform); }});
    m_factories.push_back({"远程", [this]() {
        auto *root = new QStackedWidget();

        // ===== 第 0 页：登录页 =====
        auto *loginPage = new QWidget();
        auto *loginLay = new QHBoxLayout(loginPage);
        loginLay->setContentsMargins(28, 24, 28, 24);
        loginLay->setSpacing(20);

        auto *formCard = new QFrame();
        formCard->setObjectName("remoteLoginCard");
        formCard->setStyleSheet(
            "QFrame#remoteLoginCard{background:#1a2027;border:1px solid #2a333d;border-radius:10px;}"
            "QFrame#remoteLoginCard QLineEdit,"
            "QFrame#remoteLoginCard QSpinBox,"
            "QFrame#remoteLoginCard QComboBox{background:#14191f;color:#e6edf5;"
            "border:1px solid #2a333d;border-radius:6px;padding:0 10px;font-size:13px;}"
            "QFrame#remoteLoginCard QLineEdit:focus,"
            "QFrame#remoteLoginCard QSpinBox:focus,"
            "QFrame#remoteLoginCard QComboBox:focus{border-color:#4a9eff;}"
            "QFrame#remoteLoginCard QComboBox QAbstractItemView{background:#14191f;"
            "color:#e6edf5;border:1px solid #2a333d;selection-background-color:#26466e;}"
            "QFrame#remoteLoginCard QLabel{color:#9aa7b5;}");
        auto *formLay = new QVBoxLayout(formCard);
        formLay->setContentsMargins(28, 24, 28, 24);
        formLay->setSpacing(14);

        auto *title = new QLabel("远程连接");
        QFont tf = title->font(); tf.setPointSize(16); tf.setBold(true); title->setFont(tf);
        title->setStyleSheet("color:#e8eef5;");
        formLay->addWidget(title);

        auto *grid = new QFormLayout();
        grid->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        grid->setHorizontalSpacing(14);
        grid->setVerticalSpacing(12);

        auto *hostEdit = new QLineEdit();
        hostEdit->setPlaceholderText("主机 IP 或域名");
        hostEdit->setFixedHeight(34);
        grid->addRow("主机:", hostEdit);

        auto *portBox = new QSpinBox();
        portBox->setRange(1, 65535);
        portBox->setValue(AppSettings::instance()->stringValue(
            AppSettings::keyRemotePort(), QStringLiteral("22")).toInt());
        portBox->setFixedHeight(34);
        grid->addRow("端口:", portBox);

        auto *userEdit = new QLineEdit(AppSettings::instance()->stringValue(
            AppSettings::keyRemoteUser(), QStringLiteral("root")));
        userEdit->setFixedHeight(34);
        grid->addRow("用户:", userEdit);

        auto *modeBox = new QComboBox();
        modeBox->addItems({tr("密码登录"), tr("密钥登录")});
        modeBox->setFixedHeight(34);
        grid->addRow("认证方式:", modeBox);

        // 凭据输入：按认证方式在密码 / 密钥文件之间切换
        auto *credStack = new QStackedWidget();
        auto *passEdit = new QLineEdit();
        passEdit->setEchoMode(QLineEdit::Password);
        passEdit->setPlaceholderText("登录密码");
        passEdit->setFixedHeight(34);
        credStack->addWidget(passEdit);   // 0: 密码

        auto *keyRow = new QWidget();
        auto *keyLay = new QHBoxLayout(keyRow);
        keyLay->setContentsMargins(0, 0, 0, 0);
        keyLay->setSpacing(6);
        auto *keyEdit = new QLineEdit();
        keyEdit->setPlaceholderText("私钥路径，如 C:\\Users\\you\\.ssh\\id_ed25519");
        keyEdit->setFixedHeight(34);
        auto *keyBrowse = new QPushButton(tr("浏览…"));
        keyBrowse->setFixedHeight(34);
        keyBrowse->setCursor(Qt::PointingHandCursor);
        keyLay->addWidget(keyEdit, 1);
        keyLay->addWidget(keyBrowse);
        credStack->addWidget(keyRow);     // 1: 密钥
        grid->addRow("凭据:", credStack);

        connect(modeBox, &QComboBox::currentIndexChanged, credStack,
                [credStack](int idx) { credStack->setCurrentIndex(idx); });
        connect(keyBrowse, &QPushButton::clicked, [keyEdit]() {
            const QString f = QFileDialog::getOpenFileName(nullptr, tr("选择私钥文件"));
            if (!f.isEmpty())
                keyEdit->setText(f);
        });

        auto *connectBtn = new QPushButton(tr("连接"));
        connectBtn->setFixedHeight(38);
        connectBtn->setCursor(Qt::PointingHandCursor);
        connectBtn->setStyleSheet(
            "QPushButton{background:#4a9eff;color:#fff;font-weight:bold;border:none;"
            "border-radius:6px;padding:8px 0;font-size:14px;}"
            "QPushButton:hover{background:#66adff;}"
            "QPushButton:pressed{background:#3a86d9;}");
        formLay->addLayout(grid);
        formLay->addWidget(connectBtn);
        formLay->addStretch(1);

        // 登录历史
        auto *histCard = new QFrame();
        histCard->setObjectName("remoteHistCard");
        histCard->setStyleSheet(
            "QFrame#remoteHistCard{background:#1a2027;border:1px solid #2a333d;border-radius:10px;}");
        auto *histLay = new QVBoxLayout(histCard);
        histLay->setContentsMargins(20, 18, 20, 18);
        histLay->setSpacing(10);
        auto *histTitle = new QLabel("登录历史");
        QFont htf = histTitle->font(); htf.setPointSize(14); htf.setBold(true); histTitle->setFont(htf);
        histTitle->setStyleSheet("color:#e8eef5;");
        auto *histList = new QListWidget();
        histList->setStyleSheet(
            "QListWidget{background:#14191f;border:1px solid #2a333d;border-radius:6px;"
            "color:#cfd6df;font-size:13px;}"
            "QListWidget::item{padding:8px 10px;border-radius:5px;margin:1px;} "
            "QListWidget::item:selected{background:#26466e;color:#fff;}");
        histLay->addWidget(histTitle);
        histLay->addWidget(histList, 1);

        // 居中布局：表单与历史各自保持合理宽度，多余空间留给两侧
        formCard->setFixedWidth(400);
        histCard->setFixedWidth(380);
        loginLay->addStretch(1);
        loginLay->addWidget(formCard, 0);
        loginLay->addWidget(histCard, 0);
        loginLay->addStretch(1);

        // ===== 第 1 页：多会话 QTabWidget =====
        auto *mainPage = new QWidget();
        auto *mainLay = new QVBoxLayout(mainPage);
        mainLay->setContentsMargins(10, 10, 10, 10);
        mainLay->setSpacing(10);

        auto *topBar = new QHBoxLayout();
        auto *backBtn = new QPushButton(tr("← 返回登录"));
        backBtn->setCursor(Qt::PointingHandCursor);
        backBtn->setFocusPolicy(Qt::NoFocus);
        backBtn->setStyleSheet(
            "QPushButton{background:#242a31;color:#cfd6df;border:1px solid #2a333d;"
            "border-radius:6px;padding:6px 14px;font-size:13px;}"
            "QPushButton:hover{background:#2f3946;}");
        auto *connInfo = new QLabel(tr("未连接"));
        connInfo->setStyleSheet("color:#9aa7b5;font-size:13px;");
        topBar->addWidget(backBtn);
        topBar->addSpacing(12);
        topBar->addWidget(connInfo);
        topBar->addStretch(1);
        mainLay->addLayout(topBar);

        auto *sessionsTabs = new QTabWidget();
        sessionsTabs->setTabsClosable(true);
        sessionsTabs->setMovable(true);
        sessionsTabs->setStyleSheet(
            "QTabWidget::pane{border:1px solid #2a333d;border-radius:6px;background:#0d1117;top:-1px;}"
            "QTabBar::tab{background:#242a31;color:#8b949e;padding:6px 14px;margin-right:2px;"
            "border-top-left-radius:6px;border-top-right-radius:6px;border:1px solid #2a333d;border-bottom:none;}"
            "QTabBar::tab:selected{background:#0d1117;color:#58a6ff;border-color:#2a333d;}"
            "QTabBar::close-button{image:none;subcontrol-position:right;padding:0 4px;}"
            "QTabBar::close-button:hover{background:#e5484d;border-radius:3px;}");
        mainLay->addWidget(sessionsTabs, 1);

        connect(backBtn, &QPushButton::clicked, root, [root]() { root->setCurrentIndex(0); });

        root->addWidget(loginPage);
        root->addWidget(mainPage);

        // 历史记录：加载 / 保存（QSettings 去重前插）
        auto loadHistory = [histList]() {
            QSettings s;
            histList->clear();
            const int n = s.value("remote/history/count", 0).toInt();
            for (int i = 0; i < n; ++i) {
                const QString host = s.value(QString("remote/history/%1/host").arg(i)).toString();
                const QString user = s.value(QString("remote/history/%1/user").arg(i)).toString();
                const int port = s.value(QString("remote/history/%1/port").arg(i), 22).toInt();
                if (host.isEmpty())
                    continue;
                histList->addItem(QString("%1@%2:%3").arg(user, host).arg(port));
            }
        };
        auto saveHistory = [](const QString &host, const QString &user, int port,
                              const QString &pass, int mode, const QString &key) {
            QSettings s;
            QList<QStringList> rows;
            const int n = s.value("remote/history/count", 0).toInt();
            for (int i = 0; i < n; ++i) {
                const QString h = s.value(QString("remote/history/%1/host").arg(i)).toString();
                const QString u = s.value(QString("remote/history/%1/user").arg(i)).toString();
                const int p = s.value(QString("remote/history/%1/port").arg(i), 22).toInt();
                if (h == host && u == user && p == port)
                    continue;   // 去重
                rows.append({h, u, QString::number(p),
                             s.value(QString("remote/history/%1/pass").arg(i)).toString(),
                             s.value(QString("remote/history/%1/mode").arg(i)).toString(),
                             s.value(QString("remote/history/%1/key").arg(i)).toString()});
            }
            rows.prepend({host, user, QString::number(port), pass,
                          QString::number(mode), key});
            s.setValue("remote/history/count", rows.size());
            for (int i = 0; i < rows.size(); ++i) {
                const QStringList &r = rows.at(i);
                s.setValue(QString("remote/history/%1/host").arg(i), r.at(0));
                s.setValue(QString("remote/history/%1/user").arg(i), r.at(1));
                s.setValue(QString("remote/history/%1/port").arg(i), r.at(2).toInt());
                s.setValue(QString("remote/history/%1/pass").arg(i), r.at(3));
                s.setValue(QString("remote/history/%1/mode").arg(i), r.at(4).toInt());
                s.setValue(QString("remote/history/%1/key").arg(i), r.at(5));
            }
        };

        auto doConnect = [this, root, sessionsTabs, hostEdit, portBox, userEdit, modeBox,
                          passEdit, keyEdit, saveHistory, loadHistory, connInfo]() {
            const QString host = hostEdit->text().trimmed();
            const QString user = userEdit->text().trimmed();
            if (host.isEmpty() || user.isEmpty())
                return;
            const int port = portBox->value();
            const int mode = modeBox->currentIndex();
            const QString pass = (mode == 0) ? passEdit->text() : QString();
            const QString key = (mode == 1) ? keyEdit->text().trimmed() : QString();
            saveHistory(host, user, port, pass, mode, key);
            loadHistory();

            auto *ctrl = new RemoteCtrlTab();
            auto *transfer = new RemoteTransferTab();
            ctrl->enterEmbeddedMode();
            transfer->enterEmbeddedMode();

            auto *split = new QSplitter(Qt::Horizontal);
            split->addWidget(ctrl);
            split->addWidget(transfer);
            split->setStretchFactor(0, 1);
            split->setStretchFactor(1, 1);
            split->setSizes({560, 560});
            split->setHandleWidth(6);

            auto *page = new QWidget();
            auto *lay = new QVBoxLayout(page);
            lay->setContentsMargins(0, 0, 0, 0);
            lay->addWidget(split);

            RemoteSession sess;
            sess.ctrl = ctrl;
            sess.transfer = transfer;
            sess.page = page;
            sess.label = QString("%1@%2").arg(user, host);
            m_sessions.append(sess);

            int idx = sessionsTabs->addTab(page, sess.label);
            sessionsTabs->setCurrentIndex(idx);

            ctrl->connectTo(host, user, port, pass, key);
            transfer->connectTo(host, user, port, pass, key);
            connInfo->setText(tr("已连接：%1:%2").arg(sess.label).arg(port));

            root->setCurrentIndex(1);
        };

        connect(sessionsTabs, &QTabWidget::tabCloseRequested,
                [this, sessionsTabs](int index) {
            QWidget *w = sessionsTabs->widget(index);
            sessionsTabs->removeTab(index);
            for (int i = 0; i < m_sessions.size(); ++i) {
                if (m_sessions[i].page == w) {
                    m_sessions.removeAt(i);
                    break;
                }
            }
            if (w) QMetaObject::invokeMethod(w, "deleteLater", Qt::QueuedConnection);
        });

        connect(sessionsTabs, &QTabWidget::currentChanged, connInfo,
                [this, sessionsTabs, connInfo](int index) {
            QWidget *w = sessionsTabs->widget(index);
            for (const RemoteSession &s : m_sessions) {
                if (s.page == w) {
                    connInfo->setText(tr("会话：%1").arg(s.label));
                    return;
                }
            }
            connInfo->setText(tr("未连接"));
        });

        connect(connectBtn, &QPushButton::clicked, doConnect);
        connect(passEdit, &QLineEdit::returnPressed, doConnect);
        connect(keyEdit, &QLineEdit::returnPressed, doConnect);

        // 双击历史记录回填表单
        connect(histList, &QListWidget::itemDoubleClicked,
                [hostEdit, portBox, userEdit, modeBox, passEdit, keyEdit, credStack, histList](
                    QListWidgetItem *item) {
            const int row = histList->row(item);
            QSettings s;
            hostEdit->setText(s.value(QString("remote/history/%1/host").arg(row)).toString());
            userEdit->setText(s.value(QString("remote/history/%1/user").arg(row)).toString());
            portBox->setValue(s.value(QString("remote/history/%1/port").arg(row), 22).toInt());
            const int mode = s.value(QString("remote/history/%1/mode").arg(row), 0).toInt();
            modeBox->setCurrentIndex(mode);
            credStack->setCurrentIndex(mode);
            if (mode == 0)
                passEdit->setText(s.value(QString("remote/history/%1/pass").arg(row)).toString());
            else
                keyEdit->setText(s.value(QString("remote/history/%1/key").arg(row)).toString());
        });

        return root;
    }});
    m_factories.push_back({"分析", [this]() { return new SoftAnalyzeTab(); }});
    m_factories.push_back({"文件", []() { return new FileTab(); }});
    m_factories.push_back({"黑客", []() { return new HackerTab(); }});
    m_factories.push_back({"沟通", []() { return new ChatTab(); }});
    m_factories.push_back({"工具", [this]() { return new ToolsTab(m_platform); }});
    m_factories.push_back({"娱乐", []() {
        auto *funHost = new QTabWidget();
        funHost->setObjectName("funHost");
        funHost->addTab(new StockTab(), "股市");
        funHost->addTab(new LanguageTab(), "语言");
        auto *gameHost = new QTabWidget();
        gameHost->setObjectName("gameHost");
        auto *lolHost = new QTabWidget();
        lolHost->setObjectName("lolHost");
        lolHost->addTab(new LeagueTab(), "启动/工具");
        lolHost->addTab(new LolPanel(), "数据面板");
        lolHost->addTab(new SquadTab(), "开黑大厅");
        gameHost->addTab(lolHost, "英雄联盟");
        const QStringList placeholders = {"都市天际线", "CSGO", "钢铁雄心"};
        for (const QString &name : placeholders) {
            auto *page = new QWidget();
            auto *lay = new QVBoxLayout(page);
            auto *lbl = new QLabel(QString("%1\n\n模块开发中，敬请期待").arg(name));
            lbl->setAlignment(Qt::AlignCenter);
            lbl->setStyleSheet("color:#7d8794;font-size:16px;");
            lay->addWidget(lbl);
            gameHost->addTab(page, name);
        }
        funHost->addTab(gameHost, "游戏");
        return funHost;
    }});
    m_factories.push_back({"智能体", []() { return new AITab(); }});

    // 首页「用户」立即实例化（登录/授权入口），其余先以占位页填充
    m_tabReal.resize(static_cast<int>(m_factories.size()));
    for (int i = 0; i < static_cast<int>(m_factories.size()); ++i) {
        if (i == 0) {
            m_tabReal[i] = m_factories[i].build();
            m_tabWidget->addTab(m_tabReal[i], m_factories[i].title);
        } else {
            m_tabWidget->addTab(new QWidget(), m_factories[i].title);
        }
    }
    
    // 记录"用户"之外的所有功能 tab 索引（授权门控用）
    for (int i = m_tabWidget->count() - 1; i >= 1; --i)
        m_gatedTabs.prepend(i);

    // 监听授权状态变化，未授权时禁用功能 tab
    AuthManager *auth = AuthManager::instance();
    auth->authorize("dev", "local");
    connect(auth, &AuthManager::authorizationChanged, this, &MainWindow::applyAuthorization);
    applyAuthorization(auth->isAuthorized());

    // 首次切换到某 tab 时才真正实例化页面；系统页首次展示后台采样一次
    connect(m_tabWidget, &QTabWidget::currentChanged, this,
            [this, sysRefreshed = false](int idx) mutable {
        if (idx < 0 || idx >= static_cast<int>(m_factories.size()))
            return;
        buildTabAt(idx);
        // 系统页（索引 1）首次展示时延迟采样，避免进入时同步阻塞 UI
        if (idx == 1 && !sysRefreshed) {
            sysRefreshed = true;
            auto *sys = qobject_cast<SystemTab*>(m_tabReal.value(idx));
            if (sys) {
                QTimer::singleShot(0, sys, &SystemTab::refreshSystemInfo);
            }
        }
    });

    QVBoxLayout *centralLayout = new QVBoxLayout(ui->centralwidget);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->addWidget(m_tabWidget);
}

// 将 idx 页真正挂到 tab 栏：首次访问时实例化并替换占位页；
// 后台预构建（prewarmNext）仅创建缓存，不插入 tab 栏，避免当前页跳变
void MainWindow::buildTabAt(int idx)
{
    if (idx < 0 || idx >= static_cast<int>(m_factories.size()))
        return;
    if (!m_tabReal.value(idx))
        m_tabReal[idx] = m_factories[idx].build();
    QWidget *w = m_tabReal.value(idx);
    if (!w)
        return;
    // 已是当前 tab 页本体（如首页「用户」）或已挂载到占位页，无需处理
    QWidget *placeholder = m_tabWidget->widget(idx);
    if (!placeholder || placeholder == w || w->parentWidget() == placeholder)
        return;
    // 把真实页面放入占位页的布局中替换内容，不增删 tab。
    // 不能用 removeTab(idx) + insertTab(idx,...) 原地替换：当 idx 恰好是当前页时，
    // removeTab 会先切走当前页并触发 currentChanged 重入 buildTabAt，重入层再次
    // removeTab 又删掉下一个 tab……如此级联，导致“点第 4 个 tab，第 5 个起全消失”。
    w->setParent(placeholder);
    auto *lay = new QVBoxLayout(placeholder);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    lay->addWidget(w);
}

// 授权通过后启动后台预热：延迟到窗口显示，再逐页预构建（构建过程不进主循环同步阻塞）
void MainWindow::startTabPrewarm()
{
    if (m_prewarmStarted)
        return;
    m_prewarmStarted = true;
    QTimer::singleShot(1200, this, [this]() { prewarmNext(1); });
}

void MainWindow::prewarmNext(int idx)
{
    if (!AuthManager::instance()->isAuthorized())
        return; // 中途退出登录则停止预热
    if (idx >= static_cast<int>(m_factories.size()))
        return;
    if (!m_tabReal.value(idx))
        m_tabReal[idx] = m_factories[idx].build(); // 仅构建缓存，不插入 tab 栏
    QTimer::singleShot(120, this, [this, idx]() { prewarmNext(idx + 1); });
}

void MainWindow::createTrayIcon()
{
    m_trayMenu = new QMenu(this);

    QAction *showAction = m_trayMenu->addAction("显示/隐藏");
    connect(showAction, &QAction::triggered, this, &MainWindow::toggleVisibility);

    m_trayMenu->addSeparator();

    QAction *quitAction = m_trayMenu->addAction("退出");
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(0, 120, 215));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(4, 4, 24, 24);
    painter.setPen(Qt::white);
    QFont font = painter.font();
    font.setPixelSize(16);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(QRect(0, 0, 32, 32), Qt::AlignCenter, "A");
    painter.end();

    m_trayIcon = new QSystemTrayIcon(this);
    m_trayIcon->setIcon(QIcon(pixmap));
    m_trayIcon->setToolTip("Assistant");
    m_trayIcon->setContextMenu(m_trayMenu);

    connect(m_trayIcon, &QSystemTrayIcon::activated,
            this, &MainWindow::onTrayActivated);

    m_trayIcon->show();
}

void MainWindow::onTrayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::DoubleClick) {
        toggleVisibility();
    }
}

void MainWindow::toggleVisibility()
{
    if (isVisible()) {
        hide();
    } else {
        show();
        raise();
        activateWindow();
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    hide();
    event->ignore();
}

// 注册全局热键：占用 F1、F2、F5，其他按键原样透传给所有应用
void MainWindow::registerHotkeys()
{
#ifdef Q_OS_WIN
    // 不携带任何修饰键，避免 Windows 系统键冲突；MOD_NOREPEAT 防连发
    RegisterHotKey(nullptr, 1, MOD_NOREPEAT, VK_F1); // F1 -> 截图
    RegisterHotKey(nullptr, 2, MOD_NOREPEAT, VK_F2); // F2 -> 钉住最后截图
    RegisterHotKey(nullptr, 3, MOD_NOREPEAT, VK_F5); // F5 -> 显示/隐藏主窗口（同托盘双击）
    RegisterHotKey(nullptr, 4, MOD_NOREPEAT, VK_F6); // F6 -> 剪贴板历史菜单
#endif
}

void MainWindow::unregisterHotkeys()
{
#ifdef Q_OS_WIN
    UnregisterHotKey(nullptr, 1);
    UnregisterHotKey(nullptr, 2);
    UnregisterHotKey(nullptr, 3);
    UnregisterHotKey(nullptr, 4);
#endif
}

#ifdef Q_OS_WIN
// 原生事件过滤：WM_HOTKEY 在 UI 线程投递，安全调用 Qt 方法
bool MainWindow::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
    Q_UNUSED(eventType);
    Q_UNUSED(result);

    MSG *msg = static_cast<MSG *>(message);
    if (msg && msg->message == WM_HOTKEY) {
        const int id = static_cast<int>(msg->wParam);
        if (id == 1) {
            doScreenshot();
            return true;
        } else if (id == 2) {
            pinLatest();
            return true;
        } else if (id == 3) {
            toggleVisibility(); // F5：显示/隐藏主窗口（同托盘双击）
            return true;
        } else if (id == 4) {
            showClipboardMenu();
            return true;
        }
    }
    return false;
}
#endif

// 只给大家说明：F2 全局钉住最后创建的浮动截图
void MainWindow::pinLatest()
{
    for (int i = m_screenshotWidgets.size() - 1; i >= 0; --i) {
        if (m_screenshotWidgets[i]) {
            m_screenshotWidgets[i]->setPinned(!m_screenshotWidgets[i]->isPinned());
            return;
        }
    }
}

void MainWindow::doScreenshot()
{
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) return;

    QPixmap fullScreen = screen->grabWindow(0);

    // 清理已关闭的悬浮项
    m_screenshotWidgets.removeAll(nullptr);

    // 新建独立的截图窗口，与已有浮动截图并存，互不影响
    ScreenshotWidget *w = new ScreenshotWidget(fullScreen);
    connect(w, &ScreenshotWidget::dismissed, this, [this, w]() {
        int idx = m_screenshotWidgets.indexOf(w);
        if (idx >= 0)
            m_screenshotWidgets[idx] = nullptr;
    });
    m_screenshotWidgets.append(w);
    w->show();
    w->raise();
    w->setFocus();
}
void MainWindow::onClipboardChanged()
{
    QString txt = QApplication::clipboard()->text();
    if (txt.isEmpty())
        return;
    m_clipHistory.removeAll(txt);
    m_clipHistory.prepend(txt);
    while (m_clipHistory.size() > kClipMax)
        m_clipHistory.removeLast();
}

void MainWindow::showClipboardMenu()
{
    // 切换式：已打开则关闭，未打开则弹出
    if (m_clipPopup && m_clipPopup->isVisible()) {
        m_clipPopup->hide();
        return;
    }

    // 复用旧弹窗（保留状态），否则新建
    if (!m_clipPopup) {
        auto *popup = new QWidget(nullptr, Qt::Popup | Qt::FramelessWindowHint);
        popup->setAttribute(Qt::WA_DeleteOnClose);
        popup->setStyleSheet("QWidget{background:#1c1f24;border:1px solid #3a4149;border-radius:6px;}");
        auto *lay = new QVBoxLayout(popup);
        lay->setContentsMargins(6, 6, 6, 6);
        lay->setSpacing(4);

        auto *title = new QLabel("  剪贴板历史（点击复制，再按 F6 关闭）");
        title->setStyleSheet("color:#8b95a1;font-size:12px;padding:4px 6px;");
        lay->addWidget(title);

        auto *list = new QListWidget();
        list->setFrameShape(QFrame::NoFrame);
        list->setStyleSheet(
            "QListWidget{background:#0d1117;color:#e6edf5;border:none;"
            "font-size:13px;padding:4px;}"
            "QListWidget::item{padding:8px 12px;border-radius:4px;}"
            "QListWidget::item:hover{background:#30363d;}"
            "QListWidget::item:selected{background:#1f6feb;color:white;}");
        list->setMaximumHeight(320);
        lay->addWidget(list);

        // 点击条目：复制到剪贴板，弹窗保持打开（可连续复制多条）
        QObject::connect(list, &QListWidget::itemClicked, popup,
            [](QListWidgetItem *item) {
                QString txt = item->data(Qt::UserRole).toString();
                if (!txt.isEmpty()) {
                    QApplication::clipboard()->setText(txt);
                }
            });

        m_clipPopup = popup;
    }

    // 每次打开都刷新列表内容（避免历史变化后弹窗内是旧数据）
    auto *list = m_clipPopup->findChild<QListWidget *>();
    if (list) {
        list->clear();
        for (int i = 0; i < m_clipHistory.size(); ++i) {
            QString txt = m_clipHistory[i];
            QString display = txt;
            display.replace(QLatin1Char('\n'), QLatin1Char(' '));
            if (display.length() > 60)
                display = display.left(60) + "...";
            auto *item = new QListWidgetItem(QString("%1.  %2").arg(i + 1).arg(display));
            item->setData(Qt::UserRole, txt);
            list->addItem(item);
        }
        if (m_clipHistory.isEmpty()) {
            auto *item = new QListWidgetItem(QString::fromUtf8("（剪贴板为空）"));
            item->setFlags(Qt::NoItemFlags);
            list->addItem(item);
        }
    }

    // 定位到鼠标位置，边界内收缩到屏幕内
    QPoint pos = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(pos);
    if (!screen) screen = QGuiApplication::primaryScreen();
    QRect avail = screen->availableGeometry();
    m_clipPopup->adjustSize();
    int w = m_clipPopup->sizeHint().width();
    int h = m_clipPopup->sizeHint().height();
    if (pos.x() + w > avail.right()) pos.setX(avail.right() - w);
    if (pos.y() + h > avail.bottom()) pos.setY(avail.bottom() - h);
    m_clipPopup->move(pos);
    m_clipPopup->show();
}
