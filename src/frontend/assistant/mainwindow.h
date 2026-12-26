#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QMenu>
#include <QAction>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QPointer>
#include <QList>
#include <QVector>
#include <functional>
#include <QAbstractNativeEventFilter>
#include <QStringList>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

class PlatformInfo;
class ScreenshotWidget;
class RemoteCtrlTab;
class RemoteTransferTab;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

#ifdef Q_OS_WIN
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;
#endif

protected:
    void closeEvent(QCloseEvent *event) override;

public slots:
    void doScreenshot();

private slots:
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void toggleVisibility();
    void pinLatest();

private:
    void createTrayIcon();
    void createTabs();
    void registerHotkeys();
    void unregisterHotkeys();
    void performCleanup();
    void showClipboardMenu();
    void onClipboardChanged();

    // 惰性实例化 + 后台预热：授权后定时逐页预构建缓存，消除首次切换打顿
    struct DeferredTab {
        QString title;
        std::function<QWidget *()> build;
    };
    QVector<DeferredTab> m_factories;   // 各根层 tab 的惰性构造器
    QVector<QWidget *> m_tabReal;       // 已实例化的页面（未挂到 tab 栏时仅为缓存）
    bool m_prewarmStarted = false;
    void buildTabAt(int idx);           // 实例化并挂载 idx 页（替换占位页）
    void startTabPrewarm();
    void prewarmNext(int idx);

    Ui::MainWindow *ui;
    QSystemTrayIcon *m_trayIcon;
    QMenu *m_trayMenu;
    QTabWidget *m_tabWidget;
    PlatformInfo *m_platform;
    QList<QPointer<ScreenshotWidget> > m_screenshotWidgets;

    struct RemoteSession {
        RemoteCtrlTab *ctrl = nullptr;
        RemoteTransferTab *transfer = nullptr;
        QWidget *page = nullptr;
        QString label;
    };
    QList<RemoteSession> m_sessions;

    // 远程登录页的重载回调（工厂构建时注册）：
    // 每次切回「远程」根层 tab 都由其重新读取助手配置，保证设置页新增/删除连接即时生效。
    std::function<void()> m_remoteHistoryReload;

    // 授权门控：记录"用户"tab 之外各功能 tab 的索引，未授权时禁用
    QList<int> m_gatedTabs;
    void applyAuthorization(bool authorized);

    QStringList m_clipHistory;
    static constexpr int kClipMax = 10;
    QPointer<QWidget> m_clipPopup;  // F6 唤起的剪贴板历史弹窗（切换式）
};

#endif // MAINWINDOW_H