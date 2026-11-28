#pragma once

#include "SystemMonitor.h"

#include <cstdint>
#include <string>
#include <vector>

namespace SystemGuard {

struct RamCleanResult {
    bool success = false;
    uint32_t processesTrimmed = 0;
    double reclaimedMB = 0.0;
    double availableBeforeMB = 0.0;
    double availableAfterMB = 0.0;
    bool fileCacheFlushed = false;
    std::wstring summaryMessage;
};

struct ProcessTerminateResult {
    bool success = false;
    uint32_t pid = 0;
    std::wstring processName;
    std::wstring message;
};

struct PingTargetResult {
    std::wstring label;
    std::wstring host;
    std::wstring resolvedIp;
    bool reachable = false;
    uint32_t avgLatencyMs = 0;
    uint32_t minLatencyMs = 0;
    uint32_t maxLatencyMs = 0;
    uint32_t jitterMs = 0;
    uint32_t ttl = 0;
    double dnsLookupMs = 0.0;
    double packetLossPercent = 100.0;
    std::wstring stabilityRating;
};

struct ExportReportResult {
    bool success = false;
    std::wstring htmlFilePath;
    std::wstring txtFilePath;
    std::wstring message;
};

class SystemOptimizer {
public:
    SystemOptimizer() = default;
    ~SystemOptimizer() = default;

    // 1. RAM Cache & Working Set Optimizer (EmptyWorkingSet + SetSystemFileCacheSize)
    RamCleanResult OptimizeWorkingSetMemory();

    // 2. Safe Process Termination (TerminateProcess)
    ProcessTerminateResult TerminateTargetProcess(uint32_t pid, const std::wstring& processName);

    // 3. Real ICMP Ping & DNS Latency Benchmark
    std::vector<PingTargetResult> RunNetworkLatencySuite();

    // 4. Desktop System Telemetry Report Export (.html & .txt)
    ExportReportResult ExportDesktopReport(
        const SystemSnapshot& snapshot,
        const std::vector<PingTargetResult>& lastPings
    );

private:
    static bool EnablePrivilege(const wchar_t* privilegeName);
    static PingTargetResult PingSingleTarget(const std::wstring& label, const std::wstring& host, int sampleCount = 3);
    static std::wstring GetDesktopDirectoryPath();
    static std::string WideToUtf8(const std::wstring& wide);
    static std::wstring FormatBytesWide(uint64_t bytes);
    static std::wstring FormatSpeedWide(double bytesPerSec);
};

} // namespace SystemGuard
