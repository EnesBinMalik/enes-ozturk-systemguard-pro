#include "SystemMonitor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>

namespace SystemGuard {

namespace {

struct MibTableDeleter {
    void operator()(PMIB_IF_TABLE2 table) const noexcept {
        if (table != nullptr) {
            ::FreeMibTable(table);
        }
    }
};
using UniqueMibIfTable = std::unique_ptr<MIB_IF_TABLE2, MibTableDeleter>;

// Compatible definition for NtQuerySystemInformation(SystemProcessorPerformanceInformation = 8)
struct SystemProcessorPerformanceInfo {
    LARGE_INTEGER IdleTime;
    LARGE_INTEGER KernelTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER DpcTime;
    LARGE_INTEGER InterruptTime;
    ULONG InterruptCount;
};

using PfnNtQuerySystemInformation = LONG(WINAPI*)(
    ULONG SystemInformationClass,
    PVOID SystemInformation,
    ULONG SystemInformationLength,
    PULONG ReturnLength
);

constexpr ULONG kSystemProcessorPerformanceInformation = 8;

} // namespace

SystemMonitor::SystemMonitor() {
    InitStaticSystemInfo();
    InitPdhCounters();

    const uint64_t nowMs = ::GetTickCount64();
    lastCpuPollTickMs_ = nowMs;
    lastNetPollTickMs_ = nowMs;
    lastSlowPollTickMs_ = nowMs;

    // Establish initial baselines
    UpdateCpuMetrics();
    UpdateMemoryMetrics();
    UpdateNetworkMetrics(0.0);
    UpdateDiskMetrics();
    UpdateProcessList(0.0);
}

SystemMonitor::~SystemMonitor() = default;

uint64_t SystemMonitor::FileTimeToUint64(const FILETIME& ft) noexcept {
    ULARGE_INTEGER uli{};
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return uli.QuadPart;
}

std::wstring SystemMonitor::ReadRegistryString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return L"";
    }

    struct HKeyCloser {
        HKEY key;
        ~HKeyCloser() noexcept {
            if (key != nullptr) {
                ::RegCloseKey(key);
            }
        }
    } keyGuard{hKey};

    DWORD type = 0;
    DWORD byteSize = 0;
    if (::RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &byteSize) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || byteSize == 0) {
        return L"";
    }

    std::wstring result(byteSize / sizeof(wchar_t), L'\0');
    if (::RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(result.data()), &byteSize) != ERROR_SUCCESS) {
        return L"";
    }

    while (!result.empty() && result.back() == L'\0') {
        result.pop_back();
    }
    return result;
}

void SystemMonitor::InitStaticSystemInfo() {
    wchar_t compName[MAX_COMPUTERNAME_LENGTH + 1]{};
    DWORD compLen = MAX_COMPUTERNAME_LENGTH + 1;
    if (::GetComputerNameW(compName, &compLen)) {
        snapshot_.computerName = compName;
    } else {
        snapshot_.computerName = L"WINDOWS-WORKSTATION";
    }

    snapshot_.cpuBrandString = ReadRegistryString(
        HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        L"ProcessorNameString"
    );
    if (snapshot_.cpuBrandString.empty()) {
        snapshot_.cpuBrandString = L"x86_64 Windows Processor";
    }
    // Trim leading/trailing spaces
    while (!snapshot_.cpuBrandString.empty() && snapshot_.cpuBrandString.front() == L' ') {
        snapshot_.cpuBrandString.erase(snapshot_.cpuBrandString.begin());
    }

    const std::wstring productName = ReadRegistryString(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        L"ProductName"
    );
    const std::wstring currentBuild = ReadRegistryString(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        L"CurrentBuildNumber"
    );
    const std::wstring displayVersion = ReadRegistryString(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        L"DisplayVersion"
    );

    if (!productName.empty()) {
        snapshot_.osVersionString = productName;
        if (!displayVersion.empty()) {
            snapshot_.osVersionString += L" " + displayVersion;
        }
        if (!currentBuild.empty()) {
            snapshot_.osVersionString += L" (Build " + currentBuild + L")";
        }
    } else {
        snapshot_.osVersionString = L"Microsoft Windows x64";
    }

    SYSTEM_INFO sysInfo{};
    ::GetNativeSystemInfo(&sysInfo);
    snapshot_.logicalCoreCount = std::max<uint32_t>(1U, sysInfo.dwNumberOfProcessors);

    snapshot_.cores.resize(snapshot_.logicalCoreCount);
    for (uint32_t i = 0; i < snapshot_.logicalCoreCount; ++i) {
        snapshot_.cores[i].coreIndex = i;
        snapshot_.cores[i].usagePercent = 0.0;
    }
    prevCoreTimes_.resize(snapshot_.logicalCoreCount);
}

void SystemMonitor::InitPdhCounters() {
    PDH_HQUERY rawQuery = nullptr;
    if (::PdhOpenQueryW(nullptr, 0, &rawQuery) != ERROR_SUCCESS) {
        return;
    }
    pdhQuery_.reset(rawQuery);

    const PDH_STATUS s1 = ::PdhAddEnglishCounterW(
        pdhQuery_.query,
        L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec",
        0,
        &diskReadCounter_
    );
    const PDH_STATUS s2 = ::PdhAddEnglishCounterW(
        pdhQuery_.query,
        L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec",
        0,
        &diskWriteCounter_
    );
    const PDH_STATUS s3 = ::PdhAddEnglishCounterW(
        pdhQuery_.query,
        L"\\PhysicalDisk(_Total)\\% Disk Time",
        0,
        &diskTimeCounter_
    );

    if (s1 == ERROR_SUCCESS && s2 == ERROR_SUCCESS && s3 == ERROR_SUCCESS) {
        ::PdhCollectQueryData(pdhQuery_.query);
        pdhReady_ = true;
    } else {
        pdhQuery_.reset();
        pdhReady_ = false;
    }
}

void SystemMonitor::UpdateCpuAndMemoryOnly() {
    snapshot_.uptimeSeconds = ::GetTickCount64() / 1000ULL;
    UpdateCpuMetrics();
    UpdateMemoryMetrics();
}

void SystemMonitor::Update() {
    const uint64_t nowMs = ::GetTickCount64();
    snapshot_.uptimeSeconds = nowMs / 1000ULL;

    UpdateCpuMetrics();
    UpdateMemoryMetrics();

    const double netElapsedSec = static_cast<double>(nowMs - lastNetPollTickMs_) / 1000.0;
    if (netElapsedSec >= 0.25 || !hasNetBaseline_) {
        UpdateNetworkMetrics(netElapsedSec);
        lastNetPollTickMs_ = nowMs;
    }

    const double slowElapsedSec = static_cast<double>(nowMs - lastSlowPollTickMs_) / 1000.0;
    if (slowElapsedSec >= 0.85 || snapshot_.disk.drives.empty()) {
        UpdateDiskMetrics();
        UpdateProcessList(slowElapsedSec);
        lastSlowPollTickMs_ = nowMs;
    }
}

void SystemMonitor::UpdateCpuMetrics() {
    // 1. Total System CPU via GetSystemTimes
    FILETIME ftIdle{}, ftKernel{}, ftUser{};
    if (::GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) {
        const uint64_t idle = FileTimeToUint64(ftIdle);
        const uint64_t kernel = FileTimeToUint64(ftKernel);
        const uint64_t user = FileTimeToUint64(ftUser);

        if (hasSysBaseline_) {
            const uint64_t idleDelta = idle - prevSysIdle_;
            const uint64_t kernelDelta = kernel - prevSysKernel_;
            const uint64_t userDelta = user - prevSysUser_;
            const uint64_t totalSys = kernelDelta + userDelta;
            if (totalSys > 0) {
                const double busy = static_cast<double>(totalSys - idleDelta);
                snapshot_.totalCpuUsagePercent = std::clamp((busy * 100.0) / static_cast<double>(totalSys), 0.0, 100.0);
            }
        }
        prevSysIdle_ = idle;
        prevSysKernel_ = kernel;
        prevSysUser_ = user;
        hasSysBaseline_ = true;
    }

    // 2. Per-Core CPU via ntdll!NtQuerySystemInformation(SystemProcessorPerformanceInformation)
    const HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
    if (ntdll != nullptr) {
        auto ntQuery = reinterpret_cast<PfnNtQuerySystemInformation>(
            ::GetProcAddress(ntdll, "NtQuerySystemInformation")
        );
        if (ntQuery != nullptr) {
            std::vector<SystemProcessorPerformanceInfo> perfBuf(snapshot_.logicalCoreCount);
            ULONG returnLen = 0;
            const LONG status = ntQuery(
                kSystemProcessorPerformanceInformation,
                perfBuf.data(),
                static_cast<ULONG>(perfBuf.size() * sizeof(SystemProcessorPerformanceInfo)),
                &returnLen
            );
            if (status >= 0) {
                const size_t actualCores = std::min<size_t>(
                    snapshot_.logicalCoreCount,
                    returnLen / sizeof(SystemProcessorPerformanceInfo)
                );

                for (size_t i = 0; i < actualCores; ++i) {
                    const int64_t idle = perfBuf[i].IdleTime.QuadPart;
                    const int64_t kernel = perfBuf[i].KernelTime.QuadPart;
                    const int64_t user = perfBuf[i].UserTime.QuadPart;

                    if (hasCoreBaseline_) {
                        const int64_t idleDelta = idle - prevCoreTimes_[i].idleTime;
                        const int64_t kernelDelta = kernel - prevCoreTimes_[i].kernelTime;
                        const int64_t userDelta = user - prevCoreTimes_[i].userTime;
                        const int64_t totalCore = kernelDelta + userDelta;
                        if (totalCore > 0) {
                            // KernelTime includes IdleTime on Windows NT
                            const double busy = static_cast<double>(totalCore - idleDelta);
                            snapshot_.cores[i].usagePercent = std::clamp(
                                (busy * 100.0) / static_cast<double>(totalCore),
                                0.0,
                                100.0
                            );
                        }
                    }

                    prevCoreTimes_[i].idleTime = idle;
                    prevCoreTimes_[i].kernelTime = kernel;
                    prevCoreTimes_[i].userTime = user;

                    auto& hist = snapshot_.cores[i].history;
                    hist.push_back(static_cast<float>(snapshot_.cores[i].usagePercent));
                    if (hist.size() > kHistoryCapacity) {
                        hist.pop_front();
                    }
                }
                hasCoreBaseline_ = true;
            }
        }
    }
}

void SystemMonitor::UpdateMemoryMetrics() {
    MEMORYSTATUSEX memStatus{};
    memStatus.dwLength = sizeof(memStatus);
    if (::GlobalMemoryStatusEx(&memStatus)) {
        snapshot_.memory.totalPhysicalBytes = memStatus.ullTotalPhys;
        snapshot_.memory.availablePhysicalBytes = memStatus.ullAvailPhys;
        snapshot_.memory.usedPhysicalBytes =
            memStatus.ullTotalPhys >= memStatus.ullAvailPhys
                ? (memStatus.ullTotalPhys - memStatus.ullAvailPhys)
                : 0;
        snapshot_.memory.physicalUsagePercent = static_cast<double>(memStatus.dwMemoryLoad);

        snapshot_.memory.totalPageFileBytes = memStatus.ullTotalPageFile;
        snapshot_.memory.availablePageFileBytes = memStatus.ullAvailPageFile;
        snapshot_.memory.usedPageFileBytes =
            memStatus.ullTotalPageFile >= memStatus.ullAvailPageFile
                ? (memStatus.ullTotalPageFile - memStatus.ullAvailPageFile)
                : 0;
        if (snapshot_.memory.totalPageFileBytes > 0) {
            snapshot_.memory.pageFileUsagePercent = std::clamp(
                (static_cast<double>(snapshot_.memory.usedPageFileBytes) * 100.0) /
                    static_cast<double>(snapshot_.memory.totalPageFileBytes),
                0.0,
                100.0
            );
        }
    }

    PERFORMANCE_INFORMATION perfInfo{};
    perfInfo.cb = sizeof(perfInfo);
    if (::GetPerformanceInfo(&perfInfo, sizeof(perfInfo))) {
        const uint64_t pageSize = static_cast<uint64_t>(perfInfo.PageSize);
        snapshot_.memory.commitTotalBytes = static_cast<uint64_t>(perfInfo.CommitTotal) * pageSize;
        snapshot_.memory.commitLimitBytes = static_cast<uint64_t>(perfInfo.CommitLimit) * pageSize;
        snapshot_.memory.kernelPagedBytes = static_cast<uint64_t>(perfInfo.KernelPaged) * pageSize;
        snapshot_.memory.kernelNonPagedBytes = static_cast<uint64_t>(perfInfo.KernelNonpaged) * pageSize;
    }
}

void SystemMonitor::UpdateNetworkMetrics(double elapsedSeconds) {
    PMIB_IF_TABLE2 rawTable = nullptr;
    if (::GetIfTable2(&rawTable) != NO_ERROR || rawTable == nullptr) {
        return;
    }
    UniqueMibIfTable tableGuard(rawTable);

    uint64_t totalRx = 0;
    uint64_t totalTx = 0;
    uint64_t bestTraffic = 0;
    std::wstring primaryAdapter;

    for (ULONG i = 0; i < rawTable->NumEntries; ++i) {
        const MIB_IF_ROW2& row = rawTable->Table[i];
        // Skip loopback and non-operational interfaces
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.OperStatus != IfOperStatusUp) {
            continue;
        }
        // Only count physical or primary hardware/tunnel network adapters
        if (!row.InterfaceAndOperStatusFlags.HardwareInterface &&
            row.Type != IF_TYPE_ETHERNET_CSMACD &&
            row.Type != IF_TYPE_IEEE80211) {
            continue;
        }

        totalRx += row.InOctets;
        totalTx += row.OutOctets;

        const uint64_t combined = row.InOctets + row.OutOctets;
        if (combined >= bestTraffic) {
            bestTraffic = combined;
            primaryAdapter = row.Description;
        }
    }

    if (!primaryAdapter.empty()) {
        snapshot_.network.activeAdapterName = primaryAdapter;
    } else if (snapshot_.network.activeAdapterName.empty()) {
        snapshot_.network.activeAdapterName = L"Active Network Adapter";
    }

    snapshot_.network.totalReceivedBytes = totalRx;
    snapshot_.network.totalSentBytes = totalTx;

    if (hasNetBaseline_ && elapsedSeconds > 0.05) {
        const uint64_t rxDelta = totalRx >= prevNetRxBytes_ ? (totalRx - prevNetRxBytes_) : 0;
        const uint64_t txDelta = totalTx >= prevNetTxBytes_ ? (totalTx - prevNetTxBytes_) : 0;

        snapshot_.network.downloadBytesPerSec = static_cast<double>(rxDelta) / elapsedSeconds;
        snapshot_.network.uploadBytesPerSec = static_cast<double>(txDelta) / elapsedSeconds;

        const double maxCurrent = std::max(snapshot_.network.downloadBytesPerSec, snapshot_.network.uploadBytesPerSec);
        snapshot_.network.peakSpeedBytesPerSec = std::max(snapshot_.network.peakSpeedBytesPerSec * 0.96, std::max(131072.0, maxCurrent * 1.15));

        const float dlKBps = static_cast<float>(snapshot_.network.downloadBytesPerSec / 1024.0);
        const float ulKBps = static_cast<float>(snapshot_.network.uploadBytesPerSec / 1024.0);

        snapshot_.network.downloadHistoryKBps.push_back(dlKBps);
        snapshot_.network.uploadHistoryKBps.push_back(ulKBps);
        if (snapshot_.network.downloadHistoryKBps.size() > kHistoryCapacity) {
            snapshot_.network.downloadHistoryKBps.pop_front();
        }
        if (snapshot_.network.uploadHistoryKBps.size() > kHistoryCapacity) {
            snapshot_.network.uploadHistoryKBps.pop_front();
        }
    }

    prevNetRxBytes_ = totalRx;
    prevNetTxBytes_ = totalTx;
    hasNetBaseline_ = true;
}

void SystemMonitor::UpdateDiskMetrics() {
    // 1. PDH Disk Throughput
    if (pdhReady_ && pdhQuery_) {
        if (::PdhCollectQueryData(pdhQuery_.query) == ERROR_SUCCESS) {
            PDH_FMT_COUNTERVALUE readVal{};
            PDH_FMT_COUNTERVALUE writeVal{};
            PDH_FMT_COUNTERVALUE timeVal{};

            if (::PdhGetFormattedCounterValue(diskReadCounter_, PDH_FMT_DOUBLE, nullptr, &readVal) == ERROR_SUCCESS) {
                snapshot_.disk.readBytesPerSec = std::max(0.0, readVal.doubleValue);
            }
            if (::PdhGetFormattedCounterValue(diskWriteCounter_, PDH_FMT_DOUBLE, nullptr, &writeVal) == ERROR_SUCCESS) {
                snapshot_.disk.writeBytesPerSec = std::max(0.0, writeVal.doubleValue);
            }
            if (::PdhGetFormattedCounterValue(diskTimeCounter_, PDH_FMT_DOUBLE, nullptr, &timeVal) == ERROR_SUCCESS) {
                snapshot_.disk.activeTimePercent = std::clamp(timeVal.doubleValue, 0.0, 100.0);
            }
        }
    }

    // 2. Logical Drives Space Enumeration
    std::vector<DriveInfo> drives;
    wchar_t driveStrings[512]{};
    const DWORD chars = ::GetLogicalDriveStringsW(static_cast<DWORD>(std::size(driveStrings) - 1), driveStrings);
    if (chars > 0 && chars < std::size(driveStrings)) {
        const wchar_t* ptr = driveStrings;
        while (*ptr != L'\0') {
            const UINT driveType = ::GetDriveTypeW(ptr);
            if (driveType == DRIVE_FIXED || driveType == DRIVE_REMOVABLE || driveType == DRIVE_RAMDISK) {
                ULARGE_INTEGER freeAvail{}, totalBytes{}, totalFree{};
                if (::GetDiskFreeSpaceExW(ptr, &freeAvail, &totalBytes, &totalFree) && totalBytes.QuadPart > 0) {
                    DriveInfo info;
                    info.rootPath = ptr;
                    info.totalBytes = totalBytes.QuadPart;
                    info.freeBytes = totalFree.QuadPart;
                    info.usedBytes = totalBytes.QuadPart >= totalFree.QuadPart
                        ? (totalBytes.QuadPart - totalFree.QuadPart)
                        : 0;
                    info.usedPercent = std::clamp(
                        (static_cast<double>(info.usedBytes) * 100.0) / static_cast<double>(info.totalBytes),
                        0.0,
                        100.0
                    );

                    wchar_t volName[MAX_PATH + 1]{};
                    wchar_t fsName[64]{};
                    if (::GetVolumeInformationW(
                            ptr,
                            volName,
                            MAX_PATH,
                            nullptr,
                            nullptr,
                            nullptr,
                            fsName,
                            63
                        )) {
                        info.volumeLabel = volName[0] != L'\0' ? volName : L"Local Disk";
                        info.fileSystem = fsName[0] != L'\0' ? fsName : L"NTFS";
                    } else {
                        info.volumeLabel = L"Local Disk";
                        info.fileSystem = L"NTFS";
                    }

                    drives.push_back(std::move(info));
                }
            }
            ptr += std::wcslen(ptr) + 1;
        }
    }

    snapshot_.disk.drives = std::move(drives);
}

void SystemMonitor::UpdateProcessList(double elapsedSeconds) {
    UniqueHandle snap(::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snap || snap.get() == INVALID_HANDLE_VALUE) {
        return;
    }

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (!::Process32FirstW(snap.get(), &pe)) {
        return;
    }

    const uint64_t nowMs = ::GetTickCount64();
    const double elapsed100ns = elapsedSeconds > 0.05
        ? elapsedSeconds * 10000000.0 * static_cast<double>(std::max<uint32_t>(1U, snapshot_.logicalCoreCount))
        : 0.0;

    std::vector<ProcessInfo> list;
    list.reserve(128);

    do {
        if (pe.th32ProcessID == 0) {
            continue;
        }

        ProcessInfo pInfo;
        pInfo.pid = pe.th32ProcessID;
        pInfo.name = pe.szExeFile;
        pInfo.threadCount = pe.cntThreads;

        UniqueHandle hProc(::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID));
        if (!hProc) {
            hProc.reset(::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID));
        }

        if (hProc) {
            PROCESS_MEMORY_COUNTERS_EX pmc{};
            pmc.cb = sizeof(pmc);
            if (::GetProcessMemoryInfo(hProc.get(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
                pInfo.workingSetBytes = pmc.WorkingSetSize;
            }

            FILETIME ftCreate{}, ftExit{}, ftKernel{}, ftUser{};
            if (::GetProcessTimes(hProc.get(), &ftCreate, &ftExit, &ftKernel, &ftUser)) {
                const uint64_t kTime = FileTimeToUint64(ftKernel);
                const uint64_t uTime = FileTimeToUint64(ftUser);

                auto it = prevProcessTimes_.find(pe.th32ProcessID);
                if (it != prevProcessTimes_.end() && elapsed100ns > 0.0) {
                    const uint64_t kDelta = kTime >= it->second.kernelTime ? (kTime - it->second.kernelTime) : 0;
                    const uint64_t uDelta = uTime >= it->second.userTime ? (uTime - it->second.userTime) : 0;
                    pInfo.cpuPercent = std::clamp(
                        (static_cast<double>(kDelta + uDelta) * 100.0) / elapsed100ns,
                        0.0,
                        100.0
                    );
                }

                prevProcessTimes_[pe.th32ProcessID] = ProcessTimeSample{kTime, uTime, nowMs};
            }
        }

        list.push_back(std::move(pInfo));
    } while (::Process32NextW(snap.get(), &pe));

    // Prune stale PID entries to prevent unbounded map growth
    for (auto it = prevProcessTimes_.begin(); it != prevProcessTimes_.end();) {
        if (nowMs - it->second.lastSeenTickMs > 10000ULL) {
            it = prevProcessTimes_.erase(it);
        } else {
            ++it;
        }
    }

    // Sort by combined CPU priority + Working Set RAM usage
    std::sort(list.begin(), list.end(), [](const ProcessInfo& a, const ProcessInfo& b) {
        const double scoreA = a.cpuPercent * 1000.0 + static_cast<double>(a.workingSetBytes) / (1024.0 * 1024.0);
        const double scoreB = b.cpuPercent * 1000.0 + static_cast<double>(b.workingSetBytes) / (1024.0 * 1024.0);
        return scoreA > scoreB;
    });

    if (list.size() > 15) {
        list.resize(15);
    }

    snapshot_.topProcesses = std::move(list);
}

} // namespace SystemGuard
