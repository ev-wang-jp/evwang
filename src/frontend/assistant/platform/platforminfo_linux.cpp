// Linux 平台实现（桩）
// 后续使用 /proc、/sys 等 Linux 原生接口替换

#include "platforminfo.h"

class PlatformInfoLinux : public PlatformInfo
{
public:
    QList<NetworkAdapter> getNetworkAdapters() override { return {}; }
    QList<ProcessInfo> getProcessList() override { return {}; }
    QList<ThreadInfo> getProcessThreads(int) override { return {}; }
    QList<ModuleInfo> getProcessModules(int) override { return {}; }
    SystemInfo getSystemInfo() override { return {}; }
};

PlatformInfo *createPlatformInfo()
{
    return new PlatformInfoLinux();
}