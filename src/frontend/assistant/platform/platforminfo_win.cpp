#include "platforminfo.h"

#include <QMap>
#include <QDebug>
#include <algorithm>

#ifdef Q_OS_WIN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <sysinfoapi.h>

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "psapi.lib")

// 安全地从系统缓冲区构造 QString：
// 限定最多读取 maxLen 个宽字符，在边界内寻找结尾符，
// 避免对未以 '\0' 结尾的系统数组调用 wcslen 越界读出超大/负数长度(触发 len>=0 断言)。
static QString safeFromWCharArray(const WCHAR *p, int maxLen)
{
    if (!p || maxLen <= 0)
        return QString();
    int n = 0;
    while (n < maxLen && p[n] != L'\0')
        ++n;
    return QString::fromWCharArray(p, n);
}

// 安全地从 ANSI 系统缓冲区构造 QString（同上，针对 char*）。
static QString safeFromCharArray(const char *p, int maxLen)
{
    if (!p || maxLen <= 0)
        return QString();
    int n = 0;
    while (n < maxLen && p[n] != '\0')
        ++n;
    return QString::fromLatin1(p, n);
}

class PlatformInfoWin : public PlatformInfo
{
public:
    QList<NetworkAdapter> getNetworkAdapters() override;
    QList<ProcessInfo> getProcessList() override;
    QList<ThreadInfo> getProcessThreads(int pid) override;
    QList<ModuleInfo> getProcessModules(int pid) override;
    QList<ProcessCpuInfo> getProcessCpuUsage() override;
    SystemInfo getSystemInfo() override;

private:
    // CPU 采样缓存：上次系统总 CPU 时间(key=-1) 与每进程 CPU 时间
    QMap<qint64, qint64> m_lastCpuTime;
    bool m_hasLastSample = false;
    int m_cpuMillisecondsWindow = 0;
};

// ---- 网络适配器 ----
QList<NetworkAdapter> PlatformInfoWin::getNetworkAdapters()
{
    QList<NetworkAdapter> adapters;

    ULONG bufLen = 15000;
    QByteArray buffer(bufLen, 0);
    PIP_ADAPTER_ADDRESSES pAddresses = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());

    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST;
    DWORD ret = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, pAddresses, &bufLen);

    if (ret == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bufLen);
        pAddresses = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
        ret = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, pAddresses, &bufLen);
    }

    if (ret != NO_ERROR)
        return adapters;

    for (PIP_ADAPTER_ADDRESSES p = pAddresses; p != nullptr; p = p->Next) {
        NetworkAdapter ad;
        ad.name = safeFromWCharArray(p->FriendlyName, 256);
        ad.description = safeFromWCharArray(p->Description, 256);
        ad.connectionName = safeFromCharArray(p->AdapterName, 64);
        ad.isUp = (p->OperStatus == IfOperStatusUp);
        ad.mtu = p->Mtu;

        // 链接速度 (bps)
        ad.linkSpeedBps = p->TransmitLinkSpeed;

        // DHCP
        ad.dhcpEnabled = (p->Flags & IP_ADAPTER_DHCP_ENABLED) != 0;

        // MAC 地址
        if (p->PhysicalAddressLength > 0) {
            QStringList macParts;
            for (ULONG i = 0; i < p->PhysicalAddressLength; ++i)
                macParts.append(QString::asprintf("%02X", p->PhysicalAddress[i]));
            ad.macAddress = macParts.join(":");
        }

        // 适配器类型
        switch (p->IfType) {
        case IF_TYPE_ETHERNET_CSMACD: ad.adapterType = QString::fromUtf8("以太网"); break;
        case IF_TYPE_IEEE80211:       ad.adapterType = QString::fromUtf8("WiFi"); break;
        case IF_TYPE_SOFTWARE_LOOPBACK: ad.adapterType = QString::fromUtf8("回环"); break;
        case IF_TYPE_TUNNEL:          ad.adapterType = QString::fromUtf8("隧道"); break;
        case IF_TYPE_PPP:             ad.adapterType = QString::fromUtf8("PPP"); break;
        default:                      ad.adapterType = QString("Type(%1)").arg(p->IfType); break;
        }

        // IP 地址和子网掩码
        for (PIP_ADAPTER_UNICAST_ADDRESS ua = p->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            SOCKADDR *addr = ua->Address.lpSockaddr;
            if (addr->sa_family == AF_INET) {
                char ip[INET_ADDRSTRLEN];
                sockaddr_in *sin = reinterpret_cast<sockaddr_in *>(addr);
                inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip));
                ad.ipAddresses.append(QString::fromLatin1(ip));

                // 子网掩码
                ULONG mask = 0;
                if (ConvertLengthToIpv4Mask(ua->OnLinkPrefixLength, &mask) == NO_ERROR) {
                    struct in_addr maskAddr;
                    maskAddr.S_un.S_addr = mask;
                    char maskStr[INET_ADDRSTRLEN];
                    inet_ntop(AF_INET, &maskAddr, maskStr, sizeof(maskStr));
                    ad.subnetMasks.append(QString::fromLatin1(maskStr));
                }
            } else if (addr->sa_family == AF_INET6) {
                char ip[INET6_ADDRSTRLEN];
                sockaddr_in6 *sin6 = reinterpret_cast<sockaddr_in6 *>(addr);
                inet_ntop(AF_INET6, &sin6->sin6_addr, ip, sizeof(ip));
                ad.ipAddresses.append(QString::fromLatin1(ip));
                ad.subnetMasks.append(QString("/%1").arg(ua->OnLinkPrefixLength));
            }
        }

        // 网关
        for (PIP_ADAPTER_GATEWAY_ADDRESS ga = p->FirstGatewayAddress; ga != nullptr; ga = ga->Next) {
            SOCKADDR *addr = ga->Address.lpSockaddr;
            if (addr->sa_family == AF_INET) {
                char ip[INET_ADDRSTRLEN];
                sockaddr_in *sin = reinterpret_cast<sockaddr_in *>(addr);
                inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip));
                ad.gateways.append(QString::fromLatin1(ip));
            }
        }

        // DNS 服务器
        for (PIP_ADAPTER_DNS_SERVER_ADDRESS dns = p->FirstDnsServerAddress; dns != nullptr; dns = dns->Next) {
            SOCKADDR *addr = dns->Address.lpSockaddr;
            if (addr->sa_family == AF_INET) {
                char ip[INET_ADDRSTRLEN];
                sockaddr_in *sin = reinterpret_cast<sockaddr_in *>(addr);
                inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip));
                ad.dnsServers.append(QString::fromLatin1(ip));
            }
        }

        adapters.append(ad);
    }

    return adapters;
}

// ---- 进程列表 ----
QList<ProcessInfo> PlatformInfoWin::getProcessList()
{
    QList<ProcessInfo> list;

    // 判断当前 OS 是否为 64 位
    static bool is64BitOS = [] {
#ifdef _WIN64
        return true;
#else
        BOOL wow = FALSE;
        IsWow64Process(GetCurrentProcess(), &wow);
        return wow != FALSE;
#endif
    }();

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return list;

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(snapshot, &pe)) {
        do {
            ProcessInfo info;
            info.pid          = pe.th32ProcessID;
            info.name         = safeFromWCharArray(pe.szExeFile, MAX_PATH);
            info.threadCount  = pe.cntThreads;
            info.priority     = pe.pcPriClassBase;
            info.commandLine  = info.name;

            HANDLE hProc = OpenProcess(
                PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
            if (hProc) {
                // 内存
                PROCESS_MEMORY_COUNTERS pmc = {};
                pmc.cb = sizeof(pmc);
                if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc)))
                    info.memoryBytes = pmc.WorkingSetSize;

                // 64 位？ (仅在 64 位 OS 上区分)
                if (is64BitOS) {
                    BOOL targetWow64 = FALSE;
                    if (IsWow64Process(hProc, &targetWow64))
                        info.is64Bit = !targetWow64;
                }

                // 句柄数
                DWORD handleCount = 0;
                if (GetProcessHandleCount(hProc, &handleCount))
                    info.handleCount = static_cast<int>(handleCount);

                // 会话 ID
                DWORD sessionId = 0;
                if (ProcessIdToSessionId(pe.th32ProcessID, &sessionId))
                    info.sessionId = static_cast<int>(sessionId);

                CloseHandle(hProc);
            }

            list.append(info);
        } while (Process32NextW(snapshot, &pe));
    }

    CloseHandle(snapshot);
    return list;
}

// ---- 线程 ----
QList<ThreadInfo> PlatformInfoWin::getProcessThreads(int pid)
{
    QList<ThreadInfo> list;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return list;

    THREADENTRY32 te = {};
    te.dwSize = sizeof(te);

    if (Thread32First(snapshot, &te)) {
        do {
            if (te.th32OwnerProcessID != static_cast<DWORD>(pid))
                continue;

            ThreadInfo info;
            info.threadId = te.th32ThreadID;
            info.priority = te.tpBasePri;
            list.append(info);
        } while (Thread32Next(snapshot, &te));
    }

    CloseHandle(snapshot);
    return list;
}

// ---- 模块 ----
QList<ModuleInfo> PlatformInfoWin::getProcessModules(int pid)
{
    QList<ModuleInfo> list;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snapshot == INVALID_HANDLE_VALUE)
        return list;

    MODULEENTRY32W me = {};
    me.dwSize = sizeof(me);

    if (Module32FirstW(snapshot, &me)) {
        do {
            ModuleInfo info;
            info.name = safeFromWCharArray(me.szModule, 256);
            info.path = safeFromWCharArray(me.szExePath, MAX_PATH);
            info.sizeBytes = me.modBaseSize;
            list.append(info);
        } while (Module32NextW(snapshot, &me));
    }

    CloseHandle(snapshot);
    return list;
}

// ---- 进程 CPU 使用率 ----
// 通过两次采样差计算各进程 CPU 使用百分比。
// 采样会跨多次调用积累缓存，首次返回全 0，后续按时间增量计算。
QList<ProcessCpuInfo> PlatformInfoWin::getProcessCpuUsage()
{
    QList<ProcessCpuInfo> result;

    // --- 系统总 CPU 时间 (GetSystemTimes) ---
    FILETIME idle, kernel, user;
    if (!GetSystemTimes(&idle, &kernel, &user))
        return result;

    auto ftToMs = [](const FILETIME &ft) -> qint64 {
        ULARGE_INTEGER ul;
        ul.LowPart = ft.dwLowDateTime;
        ul.HighPart = ft.dwHighDateTime;
        // 100ns 单位 -> ms
        return static_cast<qint64>(ul.QuadPart / 10000);
    };

    const qint64 idleMs = ftToMs(idle);
    const qint64 kernelMs = ftToMs(kernel); // 含 idle
    const qint64 userMs = ftToMs(user);
    const qint64 sysTotalMs = kernelMs + userMs;

    // --- 快照各进程 CPU 时间 ---
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return result;

    QMap<qint64, qint64> curCPU;  // pid -> 进程cpu耗时(ms), 含kernel+user
    QMap<qint64, QString> names;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            qint64 pid = static_cast<qint64>(pe.th32ProcessID);
            names.insert(pid, safeFromWCharArray(pe.szExeFile, MAX_PATH));
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (h) {
                FILETIME cr, ex, k, u;
                if (GetProcessTimes(h, &cr, &ex, &k, &u)) {
                    curCPU.insert(pid, ftToMs(k) + ftToMs(u));
                }
                CloseHandle(h);
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    // --- 若已有上次采样，按增量计算百分比 ---
    if (m_hasLastSample && sysTotalMs > m_lastCpuTime.value(-1)) {
        const qint64 totalDelta = sysTotalMs - m_lastCpuTime.value(-1);
        if (totalDelta > 0) {
            const auto itEnd = curCPU.constEnd();
            for (auto it = curCPU.constBegin(); it != itEnd; ++it) {
                const qint64 pid = it.key();
                const qint64 prev = m_lastCpuTime.value(pid, it.value());
                const qint64 procDelta = it.value() - prev;
                double pct = (totalDelta > 0)
                    ? (static_cast<double>(procDelta) / totalDelta) * 100.0
                    : 0.0;
                if (pct < 0.0) pct = 0.0;
                if (pct > 100.0 * 64.0) pct = 100.0 * 64.0; // 上限保护(多核可能>100,此处放宽)
                ProcessCpuInfo info;
                info.pid = static_cast<int>(pid);
                info.name = names.value(pid);
                info.cpuPercent = pct;
                result.append(info);
            }
            // 按 CPU 使用率降序
            std::sort(result.begin(), result.end(),
                      [](const ProcessCpuInfo &a, const ProcessCpuInfo &b) {
                          return a.cpuPercent > b.cpuPercent;
                      });
        }
    }

    // --- 存本次为下次基准 ---
    m_lastCpuTime.clear();
    m_lastCpuTime.insert(-1, sysTotalMs);
    for (auto it = curCPU.constBegin(); it != curCPU.constEnd(); ++it)
        m_lastCpuTime.insert(it.key(), it.value());
    m_hasLastSample = true;

    return result;
}

// ---- 系统信息 ----
SystemInfo PlatformInfoWin::getSystemInfo()
{
    SystemInfo info;
    info.uptimeMs = static_cast<qint64>(GetTickCount64());

    // ─── 主机名 ───
    WCHAR hostName[256] = {};
    DWORD hnSize = 256;
    GetComputerNameW(hostName, &hnSize);
    info.hostName = safeFromWCharArray(hostName, 256);

    // ─── OS 版本 ───
    info.osName = "Windows";
    OSVERSIONINFOEXW osvi = {};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
#pragma warning(push)
#pragma warning(disable: 4996)
    if (GetVersionExW(reinterpret_cast<LPOSVERSIONINFOW>(&osvi))) {
        info.osVersion = QString("%1.%2 Build %3")
            .arg(osvi.dwMajorVersion)
            .arg(osvi.dwMinorVersion)
            .arg(osvi.dwBuildNumber);
    }
#pragma warning(pop)

    // ─── 架构 ───
    SYSTEM_INFO si = {};
    GetNativeSystemInfo(&si);
    switch (si.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_AMD64: info.osArchitecture = "x64"; break;
    case PROCESSOR_ARCHITECTURE_ARM64: info.osArchitecture = "ARM64"; break;
    case PROCESSOR_ARCHITECTURE_INTEL: info.osArchitecture = "x86"; break;
    default: info.osArchitecture = "Unknown"; break;
    }
    info.logicalCores = si.dwNumberOfProcessors;

    // ─── CPU 详细信息（注册表） ───
    {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                          0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            WCHAR buf[256] = {};
            DWORD size = sizeof(buf), dwVal = 0, dwSize = sizeof(dwVal);

            if (RegQueryValueExW(hKey, L"ProcessorNameString", nullptr, nullptr,
                                 reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS)
                info.cpuModel = safeFromWCharArray(buf, 256).trimmed();

            size = sizeof(buf);
            if (RegQueryValueExW(hKey, L"VendorIdentifier", nullptr, nullptr,
                                 reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS)
                info.cpuManufacturer = safeFromWCharArray(buf, 256).trimmed();

            if (RegQueryValueExW(hKey, L"~MHz", nullptr, nullptr,
                                 reinterpret_cast<LPBYTE>(&dwVal), &dwSize) == ERROR_SUCCESS)
                info.cpuCurrentFreqMHz = static_cast<int>(dwVal);

            dwSize = sizeof(dwVal);
            if (RegQueryValueExW(hKey, L"MaxMHz", nullptr, nullptr,
                                 reinterpret_cast<LPBYTE>(&dwVal), &dwSize) == ERROR_SUCCESS)
                info.cpuMaxFreqMHz = static_cast<int>(dwVal);

            size = sizeof(buf);
            if (RegQueryValueExW(hKey, L"SocketDesignation", nullptr, nullptr,
                                 reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS)
                info.cpuSocket = safeFromWCharArray(buf, 256).trimmed();

            RegCloseKey(hKey);
        }
    }

    // ─── 物理核心数 ───
    info.physicalCores = info.logicalCores;
    {
        DWORD len = 0;
        GetLogicalProcessorInformation(nullptr, &len);
        if (len > 0) {
            QByteArray buf(len, 0);
            auto *lpi = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION>(buf.data());
            if (GetLogicalProcessorInformation(lpi, &len)) {
                int physCount = 0;
                int count = static_cast<int>(len / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
                for (int i = 0; i < count; ++i) {
                    if (lpi[i].Relationship == RelationProcessorCore)
                        ++physCount;
                }
                if (physCount > 0)
                    info.physicalCores = physCount;
            }
        }
    }

    // ─── 内存 ───
    MEMORYSTATUSEX mem = {};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        info.totalMemoryBytes = mem.ullTotalPhys;
        info.freeMemoryBytes  = mem.ullAvailPhys;
        info.totalVirtualBytes = mem.ullTotalVirtual;
        info.freeVirtualBytes  = mem.ullAvailVirtual;
        info.pageFileTotal   = mem.ullTotalPageFile;
        info.pageFileFree    = mem.ullAvailPageFile;
    }

    // ─── BIOS / 主板（注册表） ───
    {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"HARDWARE\\DESCRIPTION\\System\\BIOS",
                          0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            auto readStr = [&](const WCHAR *name) -> QString {
                WCHAR buf[256] = {};
                DWORD size = sizeof(buf);
                if (RegQueryValueExW(hKey, name, nullptr, nullptr,
                                     reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS)
                    return safeFromWCharArray(buf, 256).trimmed();
                return {};
            };
            info.biosVendor  = readStr(L"BIOSVendor");
            info.biosVersion = readStr(L"BIOSVersion");
            info.biosDate    = readStr(L"BIOSReleaseDate");
            info.motherboardManufacturer = readStr(L"BaseBoardManufacturer");
            info.motherboardProduct      = readStr(L"BaseBoardProduct");
            RegCloseKey(hKey);
        }
    }

    // ─── 磁盘 ───
    WCHAR drives[256];
    if (GetLogicalDriveStringsW(255, drives)) {
        WCHAR *p = drives;
        while (*p) {
            QString drivePath = QString::fromWCharArray(p);
            UINT type = GetDriveTypeW(p);
            if (type == DRIVE_FIXED) {
                ULARGE_INTEGER freeBytes, totalBytes, totalFreeBytes;
                if (GetDiskFreeSpaceExW(p, &freeBytes, &totalBytes, &totalFreeBytes)) {
                    SystemInfo::DiskInfo disk;
                    disk.path = drivePath;
                    WCHAR fsName[64] = {};
                    if (GetVolumeInformationW(p, nullptr, 0, nullptr, nullptr, nullptr, fsName, 64))
                        disk.fsType = safeFromWCharArray(fsName, 64);
                    disk.totalBytes = totalBytes.QuadPart;
                    disk.freeBytes = freeBytes.QuadPart;
                    info.disks.append(disk);
                }
            }
            p += wcslen(p) + 1;
        }
    }

    // ─── GPU（注册表） ───
    {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}",
                          0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            for (int idx = 0; ; ++idx) {
                WCHAR subKeyName[64];
                DWORD subKeyLen = 64;
                if (RegEnumKeyExW(hKey, idx, subKeyName, &subKeyLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                    break;

                HKEY subKey;
                if (RegOpenKeyExW(hKey, subKeyName, 0, KEY_READ, &subKey) == ERROR_SUCCESS) {
                    WCHAR buf[256] = {};
                    DWORD size = sizeof(buf);
                    if (RegQueryValueExW(subKey, L"DriverDesc", nullptr, nullptr,
                                         reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS) {
                        QString desc = safeFromWCharArray(buf, 256).trimmed();
                        if (!desc.isEmpty() && !desc.startsWith("Microsoft", Qt::CaseInsensitive)) {
                            SystemInfo::GpuInfo gpu;
                            gpu.name = desc;

                            auto readRegString = [&](const wchar_t *valueName, QString &out) {
                                WCHAR tmp[256] = {};
                                DWORD tmpSize = sizeof(tmp);
                                if (RegQueryValueExW(subKey, valueName, nullptr, nullptr,
                                                     reinterpret_cast<LPBYTE>(tmp), &tmpSize) == ERROR_SUCCESS)
                                    out = safeFromWCharArray(tmp, 256).trimmed();
                            };
                            auto readRegQword = [&](const wchar_t *valueName, qint64 &out) {
                                unsigned __int64 val = 0;
                                DWORD valType = 0;
                                DWORD valSize = sizeof(val);
                                DWORD ret = RegQueryValueExW(subKey, valueName, nullptr, &valType,
                                                             reinterpret_cast<LPBYTE>(&val), &valSize);
                                if (ret == ERROR_SUCCESS && valType == REG_QWORD)
                                    out = static_cast<qint64>(val);
                            };

                            readRegString(L"DriverVersion", gpu.driverVersion);
                            readRegString(L"DriverDate", gpu.driverDate);
                            readRegString(L"HardwareInformation.AdapterString", gpu.chipType);
                            readRegQword(L"HardwareInformation.qwMemorySize", gpu.videoMemBytes);
                            if (gpu.driverVersion.isEmpty())
                                gpu.driverVersion = QStringLiteral("-");

                            info.gpus.append(gpu);
                        }
                    }
                    RegCloseKey(subKey);
                }
                subKeyLen = 64;
            }
            RegCloseKey(hKey);
        }
    }

    // ─── 网络接口（复用 getNetworkAdapters 的完整采集，取含 IP 的接口）───
    {
        const QList<NetworkAdapter> adapters = getNetworkAdapters();
        for (const auto &ad : adapters) {
            if (ad.ipAddresses.isEmpty())
                continue;
            SystemInfo::NetIfInfo netIf;
            netIf.name = ad.name;
            netIf.macAddress = ad.macAddress;
            netIf.ipAddresses = ad.ipAddresses;
            netIf.adapterType = ad.adapterType;
            netIf.linkSpeedBps = ad.linkSpeedBps;
            netIf.mtu = ad.mtu;
            netIf.gateways = ad.gateways;
            netIf.dnsServers = ad.dnsServers;
            netIf.configuration = ad.isUp ? QStringLiteral("已连接") : QStringLiteral("未连接");
            info.networkInterfaces.append(netIf);
        }
    }

    return info;
}

// ---- 工厂函数 ----
PlatformInfo *createPlatformInfo()
{
    return new PlatformInfoWin();
}

#else
// 非 Windows 平台返回空实现的桩
class PlatformInfoStub : public PlatformInfo
{
public:
    QList<NetworkAdapter> getNetworkAdapters() override { return {}; }
    QList<ProcessInfo> getProcessList() override { return {}; }
    QList<ThreadInfo> getProcessThreads(int) override { return {}; }
    QList<ModuleInfo> getProcessModules(int) override { return {}; }
    QList<ProcessCpuInfo> getProcessCpuUsage() override { return {}; }
    SystemInfo getSystemInfo() override { return {}; }
};

PlatformInfo *createPlatformInfo()
{
    return new PlatformInfoStub();
}
#endif