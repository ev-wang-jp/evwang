#include "appnetwork.h"

#include <mutex>

namespace {
// AppNetwork 单例改为显式 new/delete 管理。原实现用 Q_GLOBAL_STATIC，但 Qt 6 的
// QGlobalStatic 已移除 destroy() 接口（Holder 只在进程静态析构阶段自动销毁，无法
// 在"事件循环仍存活"时提前释放），这正是退出崩溃(exit code 3)的根源之一。
// 这里把对象所有权收归 AppNetwork::shutdown()，由退出清理在事件循环存活阶段显式
// 删除，释放完再删除 QApplication 前的这段时间里网络线程已安全收尾。
std::once_flag g_once;
QNetworkAccessManager *g_nam = nullptr; // 只经 g_once 初始化；QT 主线程调用为主
bool g_shutdown = false;
} // namespace

namespace AppNetwork {

QNetworkAccessManager *instance()
{
    // 置位后返回空指针：退出清理阶段任何残余代码都不得再重建管理器，
    // 否则新管理器又要等到进程静态析构阶段销毁，重新引入同样的退出崩溃风险。
    if (g_shutdown)
        return nullptr;
    std::call_once(g_once, [] {
        g_nam = new QNetworkAccessManager();
        g_nam->setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    });
    return g_nam;
}

void shutdown()
{
    // 幂等：重复调用（aboutToQuit + 析构）时第二次直接短路
    if (g_shutdown)
        return;
    g_shutdown = true;
    if (g_nam) {
        // 断开与各页面/服务的连接，销毁过程中不再回调任何槽函数
        g_nam->disconnect();
        // 提前释放 TLS 会话缓存等可回收资源
        g_nam->clearAccessCache();
        // 事件循环仍存活时销毁：QNetworkAccessManager 析构会中止全部在途请求并
        // 等待网络线程收尾。若拖到进程静态析构阶段（QApplication 已销毁）才释放，
        // 其内部网络线程强制终止即触发退出崩溃（abort / exit code 3）。
        // 因 g_shutdown 已置位，删除后任何 instance() 都返回空指针，不会复活它。
        delete g_nam;
        g_nam = nullptr;
    }
}

} // namespace AppNetwork