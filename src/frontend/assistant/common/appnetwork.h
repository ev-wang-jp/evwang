#ifndef APPNETWORK_H
#define APPNETWORK_H

#include <QNetworkAccessManager>

// 全局共享的 QNetworkAccessManager 单例。
// 供各功能页签复用，避免每个 tab 各自创建连接池，
// 统一代理 / TLS session / 连接复用。
//
// QNetworkAccessManager 持有网络线程与在途请求，若任由它等到进程静态析构阶段
// （QApplication 已销毁、事件循环已停止）才释放，会在退出时触发 abort ——
// 这正是"退出程序 exit code 3"的经典根因。因此退出流程必须在事件循环仍存活时
// 调用 shutdown() 显式销毁，杜绝该全局对象进入静态析构。
namespace AppNetwork {
QNetworkAccessManager *instance();
// 退出时显式销毁全局网络管理器（幂等），中止全部在途请求并提前释放网络线程。
// 调用后 instance() 返回空指针，任何残余代码不会再重建管理器。
void shutdown();
}

#endif