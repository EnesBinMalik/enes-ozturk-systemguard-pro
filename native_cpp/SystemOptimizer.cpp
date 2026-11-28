#include "SystemOptimizer.h"

#include <icmpapi.h>
#include <shlobj.h>
#include <objbase.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>

namespace SystemGuard {

namespace {

struct CoTaskMemDeleter {
    void operator()(wchar_t* ptr) const noexcept {
        if (ptr != nullptr) {
            ::CoTaskMemFree(ptr);
        }
    }
};
using UniqueCoTaskWStr = std::unique_ptr<wchar_t, CoTaskMemDeleter>;

struct IcmpHandleDeleter {
    void operator()(HANDLE h) const noexcept {
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            ::IcmpCloseHandle(h);
        }
    }
};
using UniqueIcmpHandle = std::unique_ptr<void, IcmpHandleDeleter>;

struct AddrInfoDeleter {
    void operator()(ADDRINFOW* info) const noexcept {
        if (info != nullptr) {
            ::FreeAddrInfoW(info);
        }
    }
};
using UniqueAddrInfoW = std::unique_ptr<ADDRINFOW, AddrInfoDeleter>;

struct WsaSessionGuard {
    bool initialized = false;
    WsaSessionGuard() noexcept {
        WSADATA wsa{};
        initialized = (::WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    ~WsaSessionGuard() noexcept {
        if (initialized) {
            ::WSACleanup();
        }
    }
};

std::wstring FormatDouble(double val, int precision = 2) {
    std::wostringstream wss;
    wss << std::fixed << std::setprecision(precision) << val;
    return wss.str();
}

} // namespace

bool SystemOptimizer::EnablePrivilege(const wchar_t* privilegeName) {
    HANDLE rawToken = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &rawToken)) {
        return false;
    }
    UniqueHandle token(rawToken);

    LUID luid{};
    if (!::LookupPrivilegeValueW(nullptr, privilegeName, &luid)) {
        return false;
    }

    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    if (!::AdjustTokenPrivileges(token.get(), FALSE, &tp, sizeof(tp), nullptr, nullptr)) {
        return false;
    }
    return ::GetLastError() == ERROR_SUCCESS;
}

RamCleanResult SystemOptimizer::OptimizeWorkingSetMemory() {
    RamCleanResult result;

    MEMORYSTATUSEX memBefore{};
    memBefore.dwLength = sizeof(memBefore);
    if (!::GlobalMemoryStatusEx(&memBefore)) {
        result.summaryMessage = L"GlobalMemoryStatusEx başarısız oldu.";
        return result;
    }
    result.availableBeforeMB = static_cast<double>(memBefore.ullAvailPhys) / (1024.0 * 1024.0);

    // Attempt optional system file cache trim (succeeds when elevated)
    if (EnablePrivilege(SE_INCREASE_QUOTA_NAME)) {
        if (::SetSystemFileCacheSize(static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1), 0)) {
            result.fileCacheFlushed = true;
        }
    }
    EnablePrivilege(SE_DEBUG_NAME);

    UniqueHandle snap(::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snap || snap.get() == INVALID_HANDLE_VALUE) {
        result.summaryMessage = L"İşlem listesi anlık görüntüsü alınamadı.";
        return result;
    }

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    uint32_t trimmedCount = 0;

    if (::Process32FirstW(snap.get(), &pe)) {
        do {
            if (pe.th32ProcessID <= 4) {
                continue;
            }
            UniqueHandle hProc(::OpenProcess(
                PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_QUOTA,
                FALSE,
                pe.th32ProcessID
            ));
            if (hProc) {
                if (::EmptyWorkingSet(hProc.get())) {
                    ++trimmedCount;
                }
            }
        } while (::Process32NextW(snap.get(), &pe));
    }

    // Small settle delay for Windows Memory Manager to update standby/free lists
    ::Sleep(60);

    MEMORYSTATUSEX memAfter{};
    memAfter.dwLength = sizeof(memAfter);
    ::GlobalMemoryStatusEx(&memAfter);
    result.availableAfterMB = static_cast<double>(memAfter.ullAvailPhys) / (1024.0 * 1024.0);

    const double deltaMB = result.availableAfterMB - result.availableBeforeMB;
    result.reclaimedMB = deltaMB > 0.0 ? deltaMB : 0.0;
    result.processesTrimmed = trimmedCount;
    result.success = (trimmedCount > 0 || result.fileCacheFlushed);

    std::wostringstream wss;
    wss << trimmedCount << L" işlemin çalışma kümesi (Working Set) temizlendi. "
        << L"Kazanılan Fiziksel Bellek: +" << FormatDouble(result.reclaimedMB, 1) << L" MB";
    if (result.fileCacheFlushed) {
        wss << L" (Sistem Dosya Önbelleği dahil)";
    }
    result.summaryMessage = wss.str();
    return result;
}

ProcessTerminateResult SystemOptimizer::TerminateTargetProcess(uint32_t pid, const std::wstring& processName) {
    ProcessTerminateResult result;
    result.pid = pid;
    result.processName = processName;

    if (pid == 0 || pid == 4) {
        result.success = false;
        result.message = L"Çekirdek sistem işlemi (PID " + std::to_wstring(pid) + L") korumalıdır.";
        return result;
    }
    if (pid == ::GetCurrentProcessId()) {
        result.success = false;
        result.message = L"Enes-SystemGuard Pro kendi işlemini sonlandıramaz.";
        return result;
    }

    UniqueHandle hProc(::OpenProcess(PROCESS_TERMINATE, FALSE, pid));
    if (!hProc) {
        const DWORD err = ::GetLastError();
        result.success = false;
        result.message = L"İşleme erişim reddedildi (Yönetici izni gerekebilir, Kod: " + std::to_wstring(err) + L").";
        return result;
    }

    if (!::TerminateProcess(hProc.get(), 1)) {
        const DWORD err = ::GetLastError();
        result.success = false;
        result.message = L"TerminateProcess başarısız oldu (Kod: " + std::to_wstring(err) + L").";
        return result;
    }

    result.success = true;
    result.message = processName + L" (PID " + std::to_wstring(pid) + L") güvenli bir şekilde sonlandırıldı.";
    return result;
}

PingTargetResult SystemOptimizer::PingSingleTarget(const std::wstring& label, const std::wstring& host, int sampleCount) {
    PingTargetResult res;
    res.label = label;
    res.host = host;

    ADDRINFOW hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    const auto dnsStart = std::chrono::steady_clock::now();
    ADDRINFOW* rawAddr = nullptr;
    const int addrErr = ::GetAddrInfoW(host.c_str(), nullptr, &hints, &rawAddr);
    const auto dnsEnd = std::chrono::steady_clock::now();
    res.dnsLookupMs = std::chrono::duration<double, std::milli>(dnsEnd - dnsStart).count();

    if (addrErr != 0 || rawAddr == nullptr) {
        res.resolvedIp = L"DNS ÇÖZÜLEMEDİ";
        res.stabilityRating = L"BAĞLANTI YOK";
        return res;
    }
    UniqueAddrInfoW addrGuard(rawAddr);

    const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(rawAddr->ai_addr);
    wchar_t ipBuf[INET_ADDRSTRLEN]{};
    ::InetNtopW(AF_INET, &ipv4->sin_addr, ipBuf, INET_ADDRSTRLEN);
    res.resolvedIp = ipBuf;

    UniqueIcmpHandle icmp(::IcmpCreateFile());
    if (!icmp || icmp.get() == INVALID_HANDLE_VALUE) {
        res.stabilityRating = L"ICMP HATASI";
        return res;
    }

    const char payload[32] = "ENES-SYSTEMGUARD-PRO-PROBE-V1.0";
    std::array<uint8_t, sizeof(ICMP_ECHO_REPLY) + sizeof(payload) + 64> replyBuf{};

    uint32_t okCount = 0;
    uint32_t sumMs = 0;
    uint32_t minMs = UINT32_MAX;
    uint32_t maxMs = 0;
    uint32_t lastTtl = 0;

    for (int i = 0; i < sampleCount; ++i) {
        const DWORD replies = ::IcmpSendEcho(
            icmp.get(),
            ipv4->sin_addr.S_un.S_addr,
            const_cast<char*>(payload),
            static_cast<WORD>(sizeof(payload)),
            nullptr,
            replyBuf.data(),
            static_cast<DWORD>(replyBuf.size()),
            1200
        );

        if (replies > 0) {
            const auto* echoReply = reinterpret_cast<const ICMP_ECHO_REPLY*>(replyBuf.data());
            if (echoReply->Status == IP_SUCCESS) {
                const uint32_t rtt = static_cast<uint32_t>(echoReply->RoundTripTime);
                ++okCount;
                sumMs += rtt;
                minMs = std::min(minMs, rtt);
                maxMs = std::max(maxMs, rtt);
                lastTtl = echoReply->Options.Ttl;
            }
        }
    }

    res.packetLossPercent = (static_cast<double>(sampleCount - static_cast<int>(okCount)) * 100.0) / static_cast<double>(sampleCount);
    if (okCount > 0) {
        res.reachable = true;
        res.avgLatencyMs = sumMs / okCount;
        res.minLatencyMs = minMs;
        res.maxLatencyMs = maxMs;
        res.jitterMs = maxMs >= minMs ? (maxMs - minMs) : 0;
        res.ttl = lastTtl;

        if (res.packetLossPercent > 0.0) {
            res.stabilityRating = L"DALGALI";
        } else if (res.avgLatencyMs <= 25 && res.jitterMs <= 8) {
            res.stabilityRating = L"MÜKEMMEL";
        } else if (res.avgLatencyMs <= 65 && res.jitterMs <= 20) {
            res.stabilityRating = L"KARARLI";
        } else {
            res.stabilityRating = L"YÜKSEK GECİKME";
        }
    } else {
        res.reachable = false;
        res.stabilityRating = L"ZAMAN AŞIMI";
    }

    return res;
}

std::vector<PingTargetResult> SystemOptimizer::RunNetworkLatencySuite() {
    WsaSessionGuard wsa;
    std::vector<PingTargetResult> results;
    if (!wsa.initialized) {
        return results;
    }

    const std::array<std::pair<std::wstring, std::wstring>, 4> targets = {{
        {L"Cloudflare DNS", L"1.1.1.1"},
        {L"Google Public DNS", L"8.8.8.8"},
        {L"Quad9 Güvenlik DNS", L"9.9.9.9"},
        {L"DNS Çözümleme Testi", L"cloudflare.com"}
    }};

    results.reserve(targets.size());
    for (const auto& [label, host] : targets) {
        results.push_back(PingSingleTarget(label, host, 3));
    }
    return results;
}

std::wstring SystemOptimizer::GetDesktopDirectoryPath() {
    PWSTR rawPath = nullptr;
    if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &rawPath)) && rawPath != nullptr) {
        UniqueCoTaskWStr pathGuard(rawPath);
        return std::wstring(rawPath);
    }
    return L".";
}

std::string SystemOptimizer::WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return "";
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return "";
    }
    std::string utf8(static_cast<size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

std::wstring SystemOptimizer::FormatBytesWide(uint64_t bytes) {
    const double kb = 1024.0;
    const double mb = kb * 1024.0;
    const double gb = mb * 1024.0;
    if (static_cast<double>(bytes) >= gb) {
        return FormatDouble(static_cast<double>(bytes) / gb, 2) + L" GB";
    }
    if (static_cast<double>(bytes) >= mb) {
        return FormatDouble(static_cast<double>(bytes) / mb, 1) + L" MB";
    }
    return FormatDouble(static_cast<double>(bytes) / kb, 0) + L" KB";
}

std::wstring SystemOptimizer::FormatSpeedWide(double bytesPerSec) {
    const double mb = 1024.0 * 1024.0;
    if (bytesPerSec >= mb) {
        return FormatDouble(bytesPerSec / mb, 2) + L" MB/s";
    }
    return FormatDouble(bytesPerSec / 1024.0, 1) + L" KB/s";
}

ExportReportResult SystemOptimizer::ExportDesktopReport(
    const SystemSnapshot& snapshot,
    const std::vector<PingTargetResult>& lastPings
) {
    ExportReportResult result;

    const std::wstring desktopDir = GetDesktopDirectoryPath();
    const auto now = std::chrono::system_clock::now();
    const std::time_t nowTime = std::chrono::system_clock::to_time_t(now);
    std::tm localTm{};
    ::localtime_s(&localTm, &nowTime);

    wchar_t stampBuf[64]{};
    std::wcsftime(stampBuf, std::size(stampBuf), L"%Y%m%d_%H%M%S", &localTm);
    wchar_t humanTimeBuf[64]{};
    std::wcsftime(humanTimeBuf, std::size(humanTimeBuf), L"%d.%m.%Y %H:%M:%S", &localTm);

    const std::wstring baseName = desktopDir + L"\\Enes_SystemGuard_Pro_Rapor_" + stampBuf;
    result.htmlFilePath = baseName + L".html";
    result.txtFilePath = baseName + L".txt";

    // Write HTML Report
    {
        std::wostringstream html;
        html << L"<!DOCTYPE html><html lang=\"tr\"><head><meta charset=\"UTF-8\">"
             << L"<title>ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 Sistem Raporu</title>"
             << L"<style>"
             << L"body{background:#121417;color:#E6E8EB;font-family:'Segoe UI',sans-serif;margin:0;padding:32px;}"
             << L".container{max-width:980px;margin:0 auto;border:1px solid #D4AF37;background:#181B20;padding:28px;}"
             << L".seal{border-bottom:2px solid #D4AF37;padding-bottom:16px;margin-bottom:24px;display:flex;justify-content:space-between;align-items:center;}"
             << L".title{color:#D4AF37;font-size:22px;font-weight:700;letter-spacing:1.2px;}"
             << L".sub{color:#9BA3AF;font-size:13px;margin-top:4px;}"
             << L"h2{color:#D4AF37;font-size:15px;border-bottom:1px solid #2A2F37;padding-bottom:6px;margin-top:26px;text-transform:uppercase;letter-spacing:1px;}"
             << L"table{width:100%;border-collapse:collapse;margin-top:10px;font-size:13px;}"
             << L"th,td{padding:8px 10px;border-bottom:1px solid #242830;text-align:left;}"
             << L"th{color:#D4AF37;font-weight:600;}"
             << L".ok{color:#00FF88;font-weight:600;}.warn{color:#FFB000;font-weight:600;}"
             << L".footer{margin-top:28px;padding-top:14px;border-top:1px solid #D4AF37;font-size:12px;color:#9BA3AF;text-align:center;}"
             << L"</style></head><body><div class=\"container\">"
             << L"<div class=\"seal\"><div><div class=\"title\">ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0</div>"
             << L"<div class=\"sub\">Resmi Donanım ve Sistem Telemetri Raporu &bull; Yapımcı &amp; Baş Mimar: Enes Öztürk</div></div>"
             << L"<div class=\"sub\">Tarih: " << humanTimeBuf << L"</div></div>";

        html << L"<h2>1. Sistem Özeti</h2><table>"
             << L"<tr><th>Bilgisayar Adı</th><td>" << snapshot.computerName << L"</td><th>İşletim Sistemi</th><td>" << snapshot.osVersionString << L"</td></tr>"
             << L"<tr><th>İşlemci</th><td>" << snapshot.cpuBrandString << L" (" << snapshot.logicalCoreCount << L" Çekirdek)</td>"
             << L"<th>Toplam CPU Yükü</th><td class=\"ok\">" << FormatDouble(snapshot.totalCpuUsagePercent, 1) << L" %</td></tr>"
             << L"<tr><th>Fiziksel RAM</th><td>" << FormatBytesWide(snapshot.memory.usedPhysicalBytes) << L" / " << FormatBytesWide(snapshot.memory.totalPhysicalBytes)
             << L" (" << FormatDouble(snapshot.memory.physicalUsagePercent, 1) << L"%)</td>"
             << L"<th>Sayfa Dosyası (Pagefile)</th><td>" << FormatBytesWide(snapshot.memory.usedPageFileBytes) << L" / " << FormatBytesWide(snapshot.memory.totalPageFileBytes) << L"</td></tr>"
             << L"<tr><th>Ağ İndirme / Yükleme</th><td class=\"ok\">" << FormatSpeedWide(snapshot.network.downloadBytesPerSec) << L" &darr; / " << FormatSpeedWide(snapshot.network.uploadBytesPerSec) << L" &uarr;</td>"
             << L"<th>Disk Okuma / Yazma</th><td class=\"warn\">" << FormatSpeedWide(snapshot.disk.readBytesPerSec) << L" R / " << FormatSpeedWide(snapshot.disk.writeBytesPerSec) << L" W</td></tr>"
             << L"</table>";

        html << L"<h2>2. Depolama Sürücüleri</h2><table><tr><th>Sürücü</th><th>Etiket</th><th>Dosya Sistemi</th><th>Kullanılan</th><th>Boş</th><th>Toplam</th><th>Doluluk</th></tr>";
        for (const auto& d : snapshot.disk.drives) {
            html << L"<tr><td>" << d.rootPath << L"</td><td>" << d.volumeLabel << L"</td><td>" << d.fileSystem
                 << L"</td><td>" << FormatBytesWide(d.usedBytes) << L"</td><td>" << FormatBytesWide(d.freeBytes)
                 << L"</td><td>" << FormatBytesWide(d.totalBytes) << L"</td><td>" << FormatDouble(d.usedPercent, 1) << L"%</td></tr>";
        }
        html << L"</table>";

        html << L"<h2>3. En Yüksek Kaynak Tüketen İlk 15 İşlem</h2><table><tr><th>PID</th><th>Uygulama</th><th>CPU %</th><th>Working Set RAM</th><th>İş Parçacığı</th></tr>";
        for (const auto& p : snapshot.topProcesses) {
            html << L"<tr><td>" << p.pid << L"</td><td>" << p.name << L"</td><td>" << FormatDouble(p.cpuPercent, 1)
                 << L"%</td><td>" << FormatBytesWide(p.workingSetBytes) << L"</td><td>" << p.threadCount << L"</td></tr>";
        }
        html << L"</table>";

        if (!lastPings.empty()) {
            html << L"<h2>4. Ağ Gecikmesi (ICMP Ping &amp; DNS) Sonuçları</h2><table><tr><th>Hedef</th><th>IP</th><th>Ort. Ping</th><th>Jitter</th><th>DNS</th><th>Kayıp</th><th>Kararlılık</th></tr>";
            for (const auto& ping : lastPings) {
                html << L"<tr><td>" << ping.label << L" (" << ping.host << L")</td><td>" << ping.resolvedIp
                     << L"</td><td>" << ping.avgLatencyMs << L" ms</td><td>" << ping.jitterMs << L" ms</td><td>"
                     << FormatDouble(ping.dnsLookupMs, 1) << L" ms</td><td>" << FormatDouble(ping.packetLossPercent, 0)
                     << L"%</td><td class=\"" << (ping.reachable ? L"ok" : L"warn") << L"\">" << ping.stabilityRating << L"</td></tr>";
            }
            html << L"</table>";
        }

        html << L"<div class=\"footer\">ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 &bull; Kişisel Donanım ve Sistem Telemetri Merkezi &bull; Tüm Veriler Windows Çekirdeğinden Gerçek Zamanlı Okunmuştur.</div>"
             << L"</div></body></html>";

        std::ofstream out(std::filesystem::path(result.htmlFilePath), std::ios::binary);
        if (out.is_open()) {
            const std::string utf8 = WideToUtf8(html.str());
            out.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
            result.success = true;
        }
    }

    // Write Plain Text Report
    {
        std::wostringstream txt;
        txt << L"====================================================================\r\n"
            << L"  ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0 | SİSTEM TELEMETRİ RAPORU\r\n"
            << L"  Yapımcı & Baş Mimar: Enes Öztürk\r\n"
            << L"  Rapor Tarihi: " << humanTimeBuf << L"\r\n"
            << L"====================================================================\r\n\r\n"
            << L"Bilgisayar : " << snapshot.computerName << L"\r\n"
            << L"İşletim Sis: " << snapshot.osVersionString << L"\r\n"
            << L"İşlemci    : " << snapshot.cpuBrandString << L" (" << snapshot.logicalCoreCount << L" Çekirdek)\r\n"
            << L"CPU Yükü   : " << FormatDouble(snapshot.totalCpuUsagePercent, 1) << L" %\r\n"
            << L"Fiziksel RAM: " << FormatBytesWide(snapshot.memory.usedPhysicalBytes) << L" / "
            << FormatBytesWide(snapshot.memory.totalPhysicalBytes) << L" (" << FormatDouble(snapshot.memory.physicalUsagePercent, 1) << L"%)\r\n"
            << L"Pagefile   : " << FormatBytesWide(snapshot.memory.usedPageFileBytes) << L" / "
            << FormatBytesWide(snapshot.memory.totalPageFileBytes) << L"\r\n"
            << L"Ağ Trafiği : " << FormatSpeedWide(snapshot.network.downloadBytesPerSec) << L" IN / "
            << FormatSpeedWide(snapshot.network.uploadBytesPerSec) << L" OUT\r\n"
            << L"Disk I/O   : " << FormatSpeedWide(snapshot.disk.readBytesPerSec) << L" READ / "
            << FormatSpeedWide(snapshot.disk.writeBytesPerSec) << L" WRITE\r\n\r\n"
            << L"--- İLK 15 İŞLEM ---\r\n";

        for (const auto& p : snapshot.topProcesses) {
            txt << L"PID " << std::setw(6) << p.pid << L" | " << std::setw(26) << std::left << p.name
                << L" | CPU: " << std::setw(5) << FormatDouble(p.cpuPercent, 1) << L"% | RAM: "
                << FormatBytesWide(p.workingSetBytes) << L"\r\n";
        }
        txt << L"\r\n====================================================================\r\n"
            << L"  Mühür: ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0\r\n"
            << L"====================================================================\r\n";

        std::ofstream outTxt(std::filesystem::path(result.txtFilePath), std::ios::binary);
        if (outTxt.is_open()) {
            const std::string utf8 = WideToUtf8(txt.str());
            outTxt.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
        }
    }

    if (result.success) {
        result.message = L"Enes Öztürk Sistem Raporu masaüstüne kaydedildi: " + result.htmlFilePath;
    } else {
        result.message = L"Rapor masaüstüne yazılamadı.";
    }
    return result;
}

} // namespace SystemGuard
