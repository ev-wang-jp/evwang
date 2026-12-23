#ifndef PLATFORMINFO_H
#define PLATFORMINFO_H

#include <QString>
#include <QList>

struct NetworkAdapter {
    QString name;
    QString description;
    QString connectionName;
    QString macAddress;
    QStringList ipAddresses;
    QStringList subnetMasks;
    QStringList gateways;
    QStringList dnsServers;
    QString adapterType;
    bool isUp = false;
    bool dhcpEnabled = false;
    int mtu = 0;
    qint64 linkSpeedBps = 0;
};

struct ProcessInfo {
    int pid = 0;
    QString name;
    QString commandLine;
    qint64 memoryBytes = 0;
    int threadCount = 0;
    int priority = 0;
    bool is64Bit = false;
    int handleCount = 0;
    int sessionId = 0;
};

struct ThreadInfo {
    int threadId = 0;
    int priority = 0;
    QString state;
};

struct ProcessCpuInfo {
    int pid = 0;
    QString name;
    double cpuPercent = 0.0;
};

struct ModuleInfo {
    QString name;
    QString path;
    qint64 sizeBytes = 0;
};

struct SystemInfo {
    qint64 uptimeMs = 0;   // 系统开机运行时长(毫秒)，Windows 由 GetTickCount64 提供
    // 操作系统
    QString osName;
    QString osVersion;
    QString osArchitecture;
    QString hostName;

    // CPU
    QString cpuModel;
    int physicalCores = 0;
    int logicalCores = 0;
    int cpuCurrentFreqMHz = 0;
    int cpuMaxFreqMHz = 0;
    QString cpuSocket;
    QString cpuManufacturer;

    // 内存 (单位: 字节)
    qint64 totalMemoryBytes = 0;
    qint64 freeMemoryBytes = 0;
    qint64 totalVirtualBytes = 0;
    qint64 freeVirtualBytes = 0;
    qint64 pageFileTotal = 0;
    qint64 pageFileFree = 0;

    // BIOS / 主板
    QString biosVendor;
    QString biosVersion;
    QString biosDate;
    QString motherboardManufacturer;
    QString motherboardProduct;

    // 磁盘
    struct DiskInfo {
        QString path;
        QString fsType;
        qint64 totalBytes = 0;
        qint64 freeBytes = 0;
        QString model;
        QString serialNumber;
    };
    QList<DiskInfo> disks;

    // GPU
    struct GpuInfo {
        QString name;             // 显卡名称
        QString chipType;         // 核心/芯片型号
        QString driverVersion;    // 驱动版本
        QString driverDate;       // 驱动日期
        qint64 videoMemBytes = 0; // 专用显存(字节)
    };
    QList<GpuInfo> gpus;

    // 网卡
    struct NetIfInfo {
        QString name;
        QString macAddress;
        QStringList ipAddresses;
        QString configuration;   // 连接状态/适配器类型等概要描述
        QString adapterType;
        qint64 linkSpeedBps = 0;
        int mtu = 0;
        QStringList gateways;
        QStringList dnsServers;
    };
    QList<NetIfInfo> networkInterfaces;
};

class PlatformInfo
{
public:
    virtual ~PlatformInfo() = default;

    // ---- 网络适配器 ----
    virtual QList<NetworkAdapter> getNetworkAdapters() = 0;

    // ---- 进程 ----
    virtual QList<ProcessInfo> getProcessList() = 0;
    virtual QList<ThreadInfo> getProcessThreads(int pid) = 0;
    virtual QList<ModuleInfo> getProcessModules(int pid) = 0;
    virtual QList<ProcessCpuInfo> getProcessCpuUsage() = 0;

    // ---- 系统信息 ----
    virtual SystemInfo getSystemInfo() = 0;
};

// 工厂函数：根据编译平台返回对应实现
PlatformInfo *createPlatformInfo();

#endif // PLATFORMINFO_H