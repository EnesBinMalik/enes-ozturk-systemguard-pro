#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace SystemGuard {

// RAII Wrapper for Win32 HANDLE
struct HandleDeleter {
    void operator()(HANDLE h) const noexcept {
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            ::CloseHandle(h);
        }
    }
};
using UniqueHandle = std::unique_ptr<void, HandleDeleter>;

// RAII Wrapper for PDH_HQUERY
struct PdhQueryHandle {
    PDH_HQUERY query = nullptr;
    PdhQueryHandle() = default;
    ~PdhQueryHandle() noexcept { reset(); }
    PdhQueryHandle(const PdhQueryHandle&) = delete;
    PdhQueryHandle& operator=(const PdhQueryHandle&) = delete;
    PdhQueryHandle(PdhQueryHandle&& other) noexcept : query(other.query) { other.query = nullptr; }
    PdhQueryHandle& operator=(PdhQueryHandle&& other) noexcept {
        if (this != &other) {
            reset();
            query = other.query;
            other.query = nullptr;
        }
        return *this;
    }
    void reset(PDH_HQUERY newQuery = nullptr) noexcept {
        if (query != nullptr) {
            ::PdhCloseQuery(query);
        }
        query = newQuery;
    }
    explicit operator bool() const noexcept { return query != nullptr; }
};

struct CoreTelemetry {
    uint32_t coreIndex = 0;
    double usagePercent = 0.0;
    std::deque<float> history; // Real-time oscilloscope samples [0.0f - 100.0f]
};

struct MemoryTelemetry {
    uint64_t totalPhysicalBytes = 0;
    uint64_t availablePhysicalBytes = 0;
    uint64_t usedPhysicalBytes = 0;
    double physicalUsagePercent = 0.0;

    uint64_t totalPageFileBytes = 0;
    uint64_t availablePageFileBytes = 0;
    uint64_t usedPageFileBytes = 0;
    double pageFileUsagePercent = 0.0;

    uint64_t commitTotalBytes = 0;
    uint64_t commitLimitBytes = 0;
    uint64_t kernelPagedBytes = 0;
    uint64_t kernelNonPagedBytes = 0;
};

struct NetworkTelemetry {
    std::wstring activeAdapterName;
    double downloadBytesPerSec = 0.0;
    double uploadBytesPerSec = 0.0;
    uint64_t totalReceivedBytes = 0;
    uint64_t totalSentBytes = 0;
    double peakSpeedBytesPerSec = 1024.0 * 1024.0;
    std::deque<float> downloadHistoryKBps;
    std::deque<float> uploadHistoryKBps;
};

struct DriveInfo {
    std::wstring rootPath;
    std::wstring volumeLabel;
    std::wstring fileSystem;
    uint64_t totalBytes = 0;
    uint64_t freeBytes = 0;
    uint64_t usedBytes = 0;
    double usedPercent = 0.0;
};

struct DiskTelemetry {
    double readBytesPerSec = 0.0;
    double writeBytesPerSec = 0.0;
    double activeTimePercent = 0.0;
    std::vector<DriveInfo> drives;
};

struct ProcessInfo {
    uint32_t pid = 0;
    std::wstring name;
    double cpuPercent = 0.0;
    uint64_t workingSetBytes = 0;
    uint32_t threadCount = 0;
};

struct SystemSnapshot {
    std::wstring computerName;
    std::wstring osVersionString;
    std::wstring cpuBrandString;
    uint32_t logicalCoreCount = 0;
    uint64_t uptimeSeconds = 0;

    double totalCpuUsagePercent = 0.0;
    std::vector<CoreTelemetry> cores;
    MemoryTelemetry memory;
    NetworkTelemetry network;
    DiskTelemetry disk;
    std::vector<ProcessInfo> topProcesses;
};

class SystemMonitor {
public:
    static constexpr size_t kHistoryCapacity = 120;

    SystemMonitor();
    ~SystemMonitor();

    SystemMonitor(const SystemMonitor&) = delete;
    SystemMonitor& operator=(const SystemMonitor&) = delete;

    // Polls real Windows kernel counters and updates snapshot
    void Update();

    // Fast-tick update for high-FPS oscilloscope interpolation/sampling
    void UpdateCpuAndMemoryOnly();

    const SystemSnapshot& GetSnapshot() const noexcept { return snapshot_; }

private:
    struct CoreTimeSample {
        int64_t idleTime = 0;
        int64_t kernelTime = 0;
        int64_t userTime = 0;
    };

    struct ProcessTimeSample {
        uint64_t kernelTime = 0;
        uint64_t userTime = 0;
        uint64_t lastSeenTickMs = 0;
    };

    void InitStaticSystemInfo();
    void InitPdhCounters();
    void UpdateCpuMetrics();
    void UpdateMemoryMetrics();
    void UpdateNetworkMetrics(double elapsedSeconds);
    void UpdateDiskMetrics();
    void UpdateProcessList(double elapsedSeconds);

    static uint64_t FileTimeToUint64(const FILETIME& ft) noexcept;
    static std::wstring ReadRegistryString(HKEY root, const wchar_t* subKey, const wchar_t* valueName);

    SystemSnapshot snapshot_;

    // Overall CPU delta state (GetSystemTimes)
    uint64_t prevSysIdle_ = 0;
    uint64_t prevSysKernel_ = 0;
    uint64_t prevSysUser_ = 0;
    bool hasSysBaseline_ = false;

    // Per-core CPU delta state (NtQuerySystemInformation)
    std::vector<CoreTimeSample> prevCoreTimes_;
    bool hasCoreBaseline_ = false;

    // Network delta state (GetIfTable2)
    uint64_t prevNetRxBytes_ = 0;
    uint64_t prevNetTxBytes_ = 0;
    bool hasNetBaseline_ = false;

    // Process CPU delta tracking
    std::unordered_map<uint32_t, ProcessTimeSample> prevProcessTimes_;
    uint64_t lastSlowPollTickMs_ = 0;
    uint64_t lastCpuPollTickMs_ = 0;
    uint64_t lastNetPollTickMs_ = 0;

    // PDH Query & Counters for Disk I/O
    PdhQueryHandle pdhQuery_;
    PDH_HCOUNTER diskReadCounter_ = nullptr;
    PDH_HCOUNTER diskWriteCounter_ = nullptr;
    PDH_HCOUNTER diskTimeCounter_ = nullptr;
    bool pdhReady_ = false;
};

} // namespace SystemGuard
