#include "SystemMonitor.h"
#include "SystemOptimizer.h"

#include <d2d1.h>
#include <dwrite.h>
#include <objbase.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef DrawText
#undef DrawText
#endif

namespace SystemGuard {

// Lightweight RAII smart pointer for COM interfaces (zero WRL dependency)
template <typename T>
class ComPtr {
public:
    ComPtr() noexcept = default;
    ~ComPtr() noexcept { Reset(); }

    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    ComPtr(ComPtr&& other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            Reset();
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }

    void Reset() noexcept {
        if (ptr_ != nullptr) {
            ptr_->Release();
            ptr_ = nullptr;
        }
    }

    T* Get() const noexcept { return ptr_; }
    T** Put() noexcept {
        Reset();
        return &ptr_;
    }
    T* operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

private:
    T* ptr_ = nullptr;
};

struct CoInitGuard {
    HRESULT hr = E_FAIL;
    CoInitGuard() noexcept {
        hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    }
    ~CoInitGuard() noexcept {
        if (SUCCEEDED(hr)) {
            ::CoUninitialize();
        }
    }
};

struct HitButton {
    D2D1_RECT_F rect{};
    int id = 0;
    std::wstring label;
    bool enabled = true;
    bool primary = false;
    bool danger = false;
};

struct ProcessRowHit {
    D2D1_RECT_F rect{};
    uint32_t pid = 0;
    std::wstring name;
};

enum ButtonId {
    BTN_CLEAN_RAM = 1,
    BTN_PING_TEST = 2,
    BTN_EXPORT_REPORT = 3,
    BTN_ABOUT = 4,
    BTN_TERMINATE_PROC = 5,
    BTN_TAB_PROCESSES = 6,
    BTN_TAB_PING = 7,
    BTN_MODAL_CONFIRM = 8,
    BTN_MODAL_CANCEL = 9,
    BTN_ABOUT_CLOSE = 10
};

class CockpitApp {
public:
    explicit CockpitApp(HINSTANCE hInstance)
        : hInstance_(hInstance), startTickMs_(::GetTickCount64()) {}

    ~CockpitApp() {
        if (pingThread_.joinable()) {
            pingThread_.join();
        }
        DiscardDeviceResources();
    }

    bool Initialize() {
        if (FAILED(::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.Put()))) {
            return false;
        }
        if (FAILED(::DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED,
                __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(dwriteFactory_.Put())))) {
            return false;
        }

        CreateTextFormats();

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = CockpitApp::WindowProc;
        wc.hInstance = hInstance_;
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
        wc.lpszClassName = L"EnesSystemGuardProClass";

        if (!::RegisterClassExW(&wc)) {
            return false;
        }

        hwnd_ = ::CreateWindowExW(
            0,
            wc.lpszClassName,
            L"ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0",
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            1380,
            860,
            nullptr,
            nullptr,
            hInstance_,
            this
        );

        if (hwnd_ == nullptr) {
            return false;
        }

        EnableDarkTitleBar(hwnd_);
        ::ShowWindow(hwnd_, SW_SHOW);
        ::UpdateWindow(hwnd_);

        // 60 FPS visual refresh timer (16ms)
        ::SetTimer(hwnd_, 1, 16, nullptr);
        return true;
    }

    int RunMessageLoop() {
        MSG msg{};
        while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        CockpitApp* app = nullptr;
        if (uMsg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            app = static_cast<CockpitApp*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            app->hwnd_ = hwnd;
        } else {
            app = reinterpret_cast<CockpitApp*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (app != nullptr) {
            return app->HandleMessage(uMsg, wParam, lParam);
        }
        return ::DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }

    void EnableDarkTitleBar(HWND hwnd) {
        const HMODULE dwm = ::LoadLibraryW(L"dwmapi.dll");
        if (dwm != nullptr) {
            using PfnDwmSetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
            auto fn = reinterpret_cast<PfnDwmSetAttr>(::GetProcAddress(dwm, "DwmSetWindowAttribute"));
            if (fn != nullptr) {
                const BOOL dark = TRUE;
                fn(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
            }
            ::FreeLibrary(dwm);
        }
    }

    LRESULT HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
        switch (uMsg) {
        case WM_SIZE: {
            if (renderTarget_) {
                const UINT width = LOWORD(lParam);
                const UINT height = HIWORD(lParam);
                renderTarget_->Resize(D2D1::SizeU(width, height));
            }
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = 1120;
            mmi->ptMinTrackSize.y = 740;
            return 0;
        }
        case WM_TIMER: {
            const uint64_t now = ::GetTickCount64();
            if (now - lastTelemetryUpdateMs_ >= 160) {
                monitor_.Update();
                lastTelemetryUpdateMs_ = now;
            }
            ::InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            mousePos_.x = static_cast<float>(static_cast<short>(LOWORD(lParam)));
            mousePos_.y = static_cast<float>(static_cast<short>(HIWORD(lParam)));
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(static_cast<short>(LOWORD(lParam)));
            const float y = static_cast<float>(static_cast<short>(HIWORD(lParam)));
            OnLeftClick(x, y);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            ::BeginPaint(hwnd_, &ps);
            Render();
            ::EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_DESTROY: {
            ::KillTimer(hwnd_, 1);
            ::PostQuitMessage(0);
            return 0;
        }
        default:
            return ::DefWindowProcW(hwnd_, uMsg, wParam, lParam);
        }
    }

    void CreateTextFormats() {
        dwriteFactory_->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 17.0f, L"tr-TR", titleFormat_.Put()
        );
        dwriteFactory_->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"tr-TR", headerFormat_.Put()
        );
        dwriteFactory_->CreateTextFormat(
            L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"tr-TR", monoFormat_.Put()
        );
        dwriteFactory_->CreateTextFormat(
            L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 24.0f, L"tr-TR", bigMetricFormat_.Put()
        );
        dwriteFactory_->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"tr-TR", smallFormat_.Put()
        );
        dwriteFactory_->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 30.0f, L"tr-TR", splashTitleFormat_.Put()
        );

        if (bigMetricFormat_) {
            bigMetricFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        if (splashTitleFormat_) {
            splashTitleFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }

    bool EnsureDeviceResources() {
        if (renderTarget_) {
            return true;
        }

        RECT rc{};
        ::GetClientRect(hwnd_, &rc);
        const D2D1_SIZE_U size = D2D1::SizeU(
            static_cast<UINT32>(std::max<LONG>(1L, rc.right - rc.left)),
            static_cast<UINT32>(std::max<LONG>(1L, rc.bottom - rc.top))
        );

        if (FAILED(d2dFactory_->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(),
                D2D1::HwndRenderTargetProperties(hwnd_, size),
                renderTarget_.Put()))) {
            return false;
        }

        // Core Industrial Palette: Anthracite Steel (#121417), Brushed Brass-Gold (#D4AF37), Phosphor Green (#00FF88), Amber (#FFB000)
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x121417), brushBg_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x181B20), brushPanel_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x20242B), brushPanelAlt_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x2C313A), brushBorderDim_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0xD4AF37), brushGold_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x00FF88), brushGreen_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0xFFB000), brushAmber_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0xFF4D4F), brushRed_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0xE6E8EB), brushText_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x9BA3AF), brushTextMuted_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x121417, 0.86f), brushOverlay_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0x00FF88, 0.14f), brushGreenFill_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0xFFB000, 0.14f), brushAmberFill_.Put());
        renderTarget_->CreateSolidColorBrush(D2D1::ColorF(0xD4AF37, 0.16f), brushGoldFill_.Put());

        return true;
    }

    void DiscardDeviceResources() {
        renderTarget_.Reset();
        brushBg_.Reset();
        brushPanel_.Reset();
        brushPanelAlt_.Reset();
        brushBorderDim_.Reset();
        brushGold_.Reset();
        brushGreen_.Reset();
        brushAmber_.Reset();
        brushRed_.Reset();
        brushText_.Reset();
        brushTextMuted_.Reset();
        brushOverlay_.Reset();
        brushGreenFill_.Reset();
        brushAmberFill_.Reset();
        brushGoldFill_.Reset();
    }

    static bool RectContains(const D2D1_RECT_F& r, float x, float y) noexcept {
        return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
    }

    void OnLeftClick(float x, float y) {
        // Check active buttons first
        for (const auto& btn : buttons_) {
            if (!btn.enabled || !RectContains(btn.rect, x, y)) {
                continue;
            }
            switch (btn.id) {
            case BTN_CLEAN_RAM: {
                const RamCleanResult res = optimizer_.OptimizeWorkingSetMemory();
                SetStatusBanner(res.summaryMessage, !res.success);
                monitor_.Update();
                return;
            }
            case BTN_PING_TEST: {
                StartAsyncPingSuite();
                activeBottomTab_ = 1;
                return;
            }
            case BTN_EXPORT_REPORT: {
                std::vector<PingTargetResult> pingsCopy;
                {
                    std::lock_guard<std::mutex> lock(pingMutex_);
                    pingsCopy = pingResults_;
                }
                const ExportReportResult exp = optimizer_.ExportDesktopReport(monitor_.GetSnapshot(), pingsCopy);
                SetStatusBanner(exp.message, !exp.success);
                return;
            }
            case BTN_ABOUT:
                showAboutModal_ = true;
                return;
            case BTN_ABOUT_CLOSE:
                showAboutModal_ = false;
                return;
            case BTN_TAB_PROCESSES:
                activeBottomTab_ = 0;
                return;
            case BTN_TAB_PING:
                activeBottomTab_ = 1;
                return;
            case BTN_TERMINATE_PROC:
                if (selectedPid_ != 0) {
                    showTerminateModal_ = true;
                }
                return;
            case BTN_MODAL_CONFIRM: {
                const ProcessTerminateResult tr = optimizer_.TerminateTargetProcess(selectedPid_, selectedProcessName_);
                SetStatusBanner(tr.message, !tr.success);
                showTerminateModal_ = false;
                if (tr.success) {
                    selectedPid_ = 0;
                    selectedProcessName_.clear();
                }
                monitor_.Update();
                return;
            }
            case BTN_MODAL_CANCEL:
                showTerminateModal_ = false;
                return;
            default:
                break;
            }
        }

        // Process table selection (only when no modal is blocking)
        if (!showAboutModal_ && !showTerminateModal_ && activeBottomTab_ == 0) {
            for (const auto& row : processRows_) {
                if (RectContains(row.rect, x, y)) {
                    selectedPid_ = row.pid;
                    selectedProcessName_ = row.name;
                    return;
                }
            }
        }
    }

    void SetStatusBanner(const std::wstring& msg, bool warning) {
        std::lock_guard<std::mutex> lock(statusMutex_);
        statusBanner_ = msg;
        statusIsWarning_ = warning;
    }

    std::pair<std::wstring, bool> GetStatusBanner() {
        std::lock_guard<std::mutex> lock(statusMutex_);
        return {statusBanner_, statusIsWarning_};
    }

    void StartAsyncPingSuite() {
        std::lock_guard<std::mutex> lock(pingMutex_);
        if (pingRunning_) {
            return;
        }
        pingRunning_ = true;
        SetStatusBanner(L"ICMP Ping & DNS gecikme testi başlatıldı (1.1.1.1, 8.8.8.8, 9.9.9.9, cloudflare.com)...", false);

        if (pingThread_.joinable()) {
            pingThread_.join();
        }
        pingThread_ = std::thread([this]() {
            auto results = optimizer_.RunNetworkLatencySuite();
            {
                std::lock_guard<std::mutex> g(pingMutex_);
                pingResults_ = std::move(results);
                pingRunning_ = false;
            }
            SetStatusBanner(L"Ağ gecikmesi (ICMP Ping & DNS) ölçümü tamamlandı.", false);
        });
    }

    static std::wstring FmtDouble(double v, int prec = 1) {
        std::wostringstream oss;
        oss << std::fixed << std::setprecision(prec) << v;
        return oss.str();
    }

    static std::wstring FmtBytes(uint64_t bytes) {
        const double gb = 1024.0 * 1024.0 * 1024.0;
        const double mb = 1024.0 * 1024.0;
        if (static_cast<double>(bytes) >= gb) {
            return FmtDouble(static_cast<double>(bytes) / gb, 2) + L" GB";
        }
        if (static_cast<double>(bytes) >= mb) {
            return FmtDouble(static_cast<double>(bytes) / mb, 1) + L" MB";
        }
        return FmtDouble(static_cast<double>(bytes) / 1024.0, 0) + L" KB";
    }

    static std::wstring FmtSpeed(double bytesPerSec) {
        const double mb = 1024.0 * 1024.0;
        if (bytesPerSec >= mb) {
            return FmtDouble(bytesPerSec / mb, 2) + L" MB/s";
        }
        return FmtDouble(bytesPerSec / 1024.0, 1) + L" KB/s";
    }

    static std::wstring FmtUptime(uint64_t seconds) {
        const uint64_t h = seconds / 3600ULL;
        const uint64_t m = (seconds % 3600ULL) / 60ULL;
        const uint64_t s = seconds % 60ULL;
        std::wostringstream oss;
        oss << std::setfill(L'0') << std::setw(2) << h << L":"
            << std::setw(2) << m << L":" << std::setw(2) << s;
        return oss.str();
    }

    void DrawTextStr(
        const std::wstring& text,
        IDWriteTextFormat* fmt,
        const D2D1_RECT_F& rect,
        ID2D1Brush* brush
    ) {
        if (fmt == nullptr || brush == nullptr) {
            return;
        }
        renderTarget_->DrawText(
            text.c_str(),
            static_cast<UINT32>(text.size()),
            fmt,
            rect,
            brush,
            D2D1_DRAW_TEXT_OPTIONS_CLIP
        );
    }

    void DrawButton(const HitButton& btn) {
        const bool hovered = btn.enabled && RectContains(btn.rect, mousePos_.x, mousePos_.y);
        ID2D1SolidColorBrush* fill = brushPanelAlt_.Get();
        ID2D1SolidColorBrush* border = brushBorderDim_.Get();
        ID2D1SolidColorBrush* textBrush = btn.enabled ? brushText_.Get() : brushTextMuted_.Get();

        if (btn.primary) {
            fill = hovered ? brushGold_.Get() : brushGoldFill_.Get();
            border = brushGold_.Get();
            textBrush = hovered ? brushBg_.Get() : brushGold_.Get();
        } else if (btn.danger) {
            fill = hovered ? brushRed_.Get() : brushPanelAlt_.Get();
            border = btn.enabled ? brushRed_.Get() : brushBorderDim_.Get();
            textBrush = hovered ? brushBg_.Get() : (btn.enabled ? brushRed_.Get() : brushTextMuted_.Get());
        } else if (hovered) {
            border = brushGold_.Get();
        }

        renderTarget_->FillRectangle(btn.rect, fill);
        renderTarget_->DrawRectangle(btn.rect, border, 1.0f);

        if (headerFormat_) {
            headerFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            headerFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DrawTextStr(btn.label, headerFormat_.Get(), btn.rect, textBrush);
            headerFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            headerFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        }
        buttons_.push_back(btn);
    }

    void DrawPanelFrame(const D2D1_RECT_F& rect, const std::wstring& title, const std::wstring& rightMeta = L"") {
        renderTarget_->FillRectangle(rect, brushPanel_.Get());
        renderTarget_->DrawRectangle(rect, brushBorderDim_.Get(), 1.0f);

        // Brushed copper-gold header rule
        const D2D1_RECT_F headerBar = D2D1::RectF(rect.left + 1.0f, rect.top + 1.0f, rect.right - 1.0f, rect.top + 28.0f);
        renderTarget_->FillRectangle(headerBar, brushPanelAlt_.Get());
        renderTarget_->DrawLine(
            D2D1::Point2F(rect.left, rect.top + 28.0f),
            D2D1::Point2F(rect.right, rect.top + 28.0f),
            brushGold_.Get(),
            1.0f
        );

        DrawTextStr(
            title,
            headerFormat_.Get(),
            D2D1::RectF(rect.left + 12.0f, rect.top + 5.0f, rect.right - 160.0f, rect.top + 26.0f),
            brushGold_.Get()
        );
        if (!rightMeta.empty() && smallFormat_) {
            smallFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            DrawTextStr(
                rightMeta,
                smallFormat_.Get(),
                D2D1::RectF(rect.right - 260.0f, rect.top + 6.0f, rect.right - 10.0f, rect.top + 26.0f),
                brushTextMuted_.Get()
            );
            smallFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        }
    }

    void DrawCpuOscilloscopePanel(const D2D1_RECT_F& rect, const SystemSnapshot& snap) {
        DrawPanelFrame(
            rect,
            L"CANLI OSİLOSKOP CPU DALGA FORMU",
            snap.cpuBrandString + L"  •  Toplam: " + FmtDouble(snap.totalCpuUsagePercent, 1) + L"%"
        );

        const float innerL = rect.left + 12.0f;
        const float innerT = rect.top + 36.0f;
        const float innerR = rect.right - 12.0f;
        const float innerB = rect.bottom - 12.0f;

        const size_t totalCores = snap.cores.size();
        const size_t showCores = std::min<size_t>(totalCores, 16);
        if (showCores == 0) {
            return;
        }

        const size_t cols = showCores <= 4 ? 2 : 4;
        const size_t rows = (showCores + cols - 1) / cols;
        const float gap = 8.0f;
        const float cellW = ((innerR - innerL) - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
        const float cellH = ((innerB - innerT) - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows);

        for (size_t i = 0; i < showCores; ++i) {
            const size_t r = i / cols;
            const size_t c = i % cols;
            const float x0 = innerL + static_cast<float>(c) * (cellW + gap);
            const float y0 = innerT + static_cast<float>(r) * (cellH + gap);
            const D2D1_RECT_F cell = D2D1::RectF(x0, y0, x0 + cellW, y0 + cellH);

            renderTarget_->FillRectangle(cell, brushBg_.Get());
            renderTarget_->DrawRectangle(cell, brushBorderDim_.Get(), 1.0f);

            // Subtle oscilloscope reticle grid
            for (int g = 1; g <= 3; ++g) {
                const float gy = y0 + (cellH * static_cast<float>(g) / 4.0f);
                renderTarget_->DrawLine(D2D1::Point2F(x0 + 1.0f, gy), D2D1::Point2F(x0 + cellW - 1.0f, gy), brushPanelAlt_.Get(), 1.0f);
            }

            const auto& core = snap.cores[i];
            const bool highLoad = core.usagePercent >= 75.0;
            ID2D1SolidColorBrush* traceBrush = highLoad ? brushAmber_.Get() : brushGreen_.Get();
            ID2D1SolidColorBrush* fillBrush = highLoad ? brushAmberFill_.Get() : brushGreenFill_.Get();

            if (core.history.size() >= 2) {
                ComPtr<ID2D1PathGeometry> lineGeo;
                ComPtr<ID2D1PathGeometry> areaGeo;
                d2dFactory_->CreatePathGeometry(lineGeo.Put());
                d2dFactory_->CreatePathGeometry(areaGeo.Put());

                if (lineGeo && areaGeo) {
                    ComPtr<ID2D1GeometrySink> lineSink;
                    ComPtr<ID2D1GeometrySink> areaSink;
                    lineGeo->Open(lineSink.Put());
                    areaGeo->Open(areaSink.Put());

                    const size_t count = core.history.size();
                    const float stepX = (cellW - 4.0f) / static_cast<float>(SystemMonitor::kHistoryCapacity - 1);
                    const float startX = (x0 + cellW - 2.0f) - stepX * static_cast<float>(count - 1);

                    auto yForVal = [&](float val) {
                        const float norm = std::clamp(val / 100.0f, 0.0f, 1.0f);
                        return (y0 + cellH - 3.0f) - norm * (cellH - 22.0f);
                    };

                    const D2D1_POINT_2F p0 = D2D1::Point2F(startX, yForVal(core.history[0]));
                    lineSink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
                    areaSink->BeginFigure(D2D1::Point2F(startX, y0 + cellH - 2.0f), D2D1_FIGURE_BEGIN_FILLED);
                    areaSink->AddLine(p0);

                    for (size_t k = 1; k < count; ++k) {
                        const D2D1_POINT_2F pt = D2D1::Point2F(
                            startX + static_cast<float>(k) * stepX,
                            yForVal(core.history[k])
                        );
                        lineSink->AddLine(pt);
                        areaSink->AddLine(pt);
                    }

                    areaSink->AddLine(D2D1::Point2F(startX + static_cast<float>(count - 1) * stepX, y0 + cellH - 2.0f));
                    lineSink->EndFigure(D2D1_FIGURE_END_OPEN);
                    areaSink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    lineSink->Close();
                    areaSink->Close();

                    renderTarget_->FillGeometry(areaGeo.Get(), fillBrush);
                    renderTarget_->DrawGeometry(lineGeo.Get(), traceBrush, 1.5f);
                }
            }

            std::wstring label = L"CORE " + std::to_wstring(core.coreIndex) + L"  " + FmtDouble(core.usagePercent, 0) + L"%";
            DrawTextStr(label, monoFormat_.Get(), D2D1::RectF(x0 + 6.0f, y0 + 3.0f, x0 + cellW - 6.0f, y0 + 20.0f), traceBrush);
        }
    }

    void DrawRamDialPanel(const D2D1_RECT_F& rect, const SystemSnapshot& snap) {
        DrawPanelFrame(rect, L"HİBRİT RAM & SANAL BELLEK KADRANI");

        const float cx = rect.left + (rect.right - rect.left) * 0.5f;
        const float cy = rect.top + 132.0f;
        const float radius = 78.0f;

        // Analog dial background ring & ticks (135 deg to 405 deg = 270 deg sweep)
        constexpr float kPi = 3.14159265f;
        const float startDeg = 135.0f;
        const float sweepDeg = 270.0f;

        for (int t = 0; t <= 27; ++t) {
            const float angleDeg = startDeg + (sweepDeg * static_cast<float>(t) / 27.0f);
            const float rad = angleDeg * kPi / 180.0f;
            const bool major = (t % 3 == 0);
            const float rIn = major ? (radius - 11.0f) : (radius - 6.0f);
            const float rOut = radius;
            const D2D1_POINT_2F p1 = D2D1::Point2F(cx + std::cos(rad) * rIn, cy + std::sin(rad) * rIn);
            const D2D1_POINT_2F p2 = D2D1::Point2F(cx + std::cos(rad) * rOut, cy + std::sin(rad) * rOut);
            renderTarget_->DrawLine(p1, p2, major ? brushGold_.Get() : brushBorderDim_.Get(), major ? 1.8f : 1.0f);
        }

        // Active usage arc & precision needle
        const float pct = static_cast<float>(std::clamp(snap.memory.physicalUsagePercent, 0.0, 100.0));
        const float activeSweep = sweepDeg * (pct / 100.0f);
        ID2D1SolidColorBrush* dialColor = pct >= 85.0f ? brushRed_.Get() : (pct >= 70.0f ? brushAmber_.Get() : brushGreen_.Get());

        // Draw segmented arc path
        ComPtr<ID2D1PathGeometry> arcGeo;
        d2dFactory_->CreatePathGeometry(arcGeo.Put());
        if (arcGeo && activeSweep > 1.0f) {
            ComPtr<ID2D1GeometrySink> sink;
            arcGeo->Open(sink.Put());
            const int steps = std::max(4, static_cast<int>(activeSweep / 4.0f));
            const float arcR = radius - 17.0f;
            const float r0 = startDeg * kPi / 180.0f;
            sink->BeginFigure(D2D1::Point2F(cx + std::cos(r0) * arcR, cy + std::sin(r0) * arcR), D2D1_FIGURE_BEGIN_HOLLOW);
            for (int s = 1; s <= steps; ++s) {
                const float deg = startDeg + (activeSweep * static_cast<float>(s) / static_cast<float>(steps));
                const float r = deg * kPi / 180.0f;
                sink->AddLine(D2D1::Point2F(cx + std::cos(r) * arcR, cy + std::sin(r) * arcR));
            }
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            renderTarget_->DrawGeometry(arcGeo.Get(), dialColor, 6.0f);
        }

        // Analog needle
        const float needleRad = (startDeg + activeSweep) * kPi / 180.0f;
        renderTarget_->DrawLine(
            D2D1::Point2F(cx, cy),
            D2D1::Point2F(cx + std::cos(needleRad) * (radius - 23.0f), cy + std::sin(needleRad) * (radius - 23.0f)),
            brushGold_.Get(),
            2.2f
        );
        renderTarget_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 5.0f, 5.0f), brushGold_.Get());

        // Digital Center Readout
        DrawTextStr(
            FmtDouble(pct, 0) + L"%",
            bigMetricFormat_.Get(),
            D2D1::RectF(cx - 56.0f, cy + 26.0f, cx + 56.0f, cy + 56.0f),
            dialColor
        );

        // Detailed RAM & Pagefile Metrics below dial
        const float textTop = rect.top + 224.0f;
        std::wostringstream info;
        info << L"Fiziksel Dolu : " << FmtBytes(snap.memory.usedPhysicalBytes) << L" / " << FmtBytes(snap.memory.totalPhysicalBytes) << L"\n"
             << L"Kullanılabilir  : " << FmtBytes(snap.memory.availablePhysicalBytes) << L"\n"
             << L"Sayfa Dosyası : " << FmtBytes(snap.memory.usedPageFileBytes) << L" / " << FmtBytes(snap.memory.totalPageFileBytes)
             << L" (" << FmtDouble(snap.memory.pageFileUsagePercent, 0) << L"%)\n"
             << L"Commit Yükü   : " << FmtBytes(snap.memory.commitTotalBytes);

        DrawTextStr(
            info.str(),
            monoFormat_.Get(),
            D2D1::RectF(rect.left + 14.0f, textTop, rect.right - 14.0f, rect.bottom - 10.0f),
            brushText_.Get()
        );
    }

    void DrawNetworkSpectrumPanel(const D2D1_RECT_F& rect, const SystemSnapshot& snap) {
        DrawPanelFrame(rect, L"AĞ TRAFİĞİ SPEKTRUM ANALİZÖRÜ", snap.network.activeAdapterName);

        const float graphL = rect.left + 14.0f;
        const float graphT = rect.top + 66.0f;
        const float graphR = rect.right - 14.0f;
        const float graphB = rect.bottom - 14.0f;

        // Top Live Speed Readout
        std::wstring dlStr = L"İNDİRME (RX): " + FmtSpeed(snap.network.downloadBytesPerSec);
        std::wstring ulStr = L"YÜKLEME (TX): " + FmtSpeed(snap.network.uploadBytesPerSec);
        DrawTextStr(dlStr, monoFormat_.Get(), D2D1::RectF(graphL, rect.top + 38.0f, graphL + 220.0f, rect.top + 60.0f), brushGreen_.Get());
        DrawTextStr(ulStr, monoFormat_.Get(), D2D1::RectF(graphL + 225.0f, rect.top + 38.0f, graphR, rect.top + 60.0f), brushAmber_.Get());

        const D2D1_RECT_F plot = D2D1::RectF(graphL, graphT, graphR, graphB);
        renderTarget_->FillRectangle(plot, brushBg_.Get());
        renderTarget_->DrawRectangle(plot, brushBorderDim_.Get(), 1.0f);

        const float plotW = graphR - graphL;
        const float plotH = graphB - graphT;
        const float peakKBps = static_cast<float>(std::max(128.0, snap.network.peakSpeedBytesPerSec / 1024.0));

        // Spectrum Bars for Download + Line for Upload
        const size_t dlCount = snap.network.downloadHistoryKBps.size();
        if (dlCount > 0) {
            const float barSlot = (plotW - 8.0f) / static_cast<float>(SystemMonitor::kHistoryCapacity);
            const float startX = (graphR - 4.0f) - barSlot * static_cast<float>(dlCount);
            for (size_t i = 0; i < dlCount; ++i) {
                const float norm = std::clamp(snap.network.downloadHistoryKBps[i] / peakKBps, 0.0f, 1.0f);
                const float h = std::max(2.0f, norm * (plotH - 10.0f));
                const float bx = startX + static_cast<float>(i) * barSlot;
                renderTarget_->FillRectangle(
                    D2D1::RectF(bx, graphB - 3.0f - h, bx + std::max(1.5f, barSlot - 1.0f), graphB - 3.0f),
                    brushGreen_.Get()
                );
            }
        }

        const size_t ulCount = snap.network.uploadHistoryKBps.size();
        if (ulCount >= 2) {
            ComPtr<ID2D1PathGeometry> ulGeo;
            d2dFactory_->CreatePathGeometry(ulGeo.Put());
            if (ulGeo) {
                ComPtr<ID2D1GeometrySink> sink;
                ulGeo->Open(sink.Put());
                const float stepX = (plotW - 8.0f) / static_cast<float>(SystemMonitor::kHistoryCapacity - 1);
                const float startX = (graphR - 4.0f) - stepX * static_cast<float>(ulCount - 1);
                auto yVal = [&](float kbps) {
                    const float norm = std::clamp(kbps / peakKBps, 0.0f, 1.0f);
                    return (graphB - 3.0f) - norm * (plotH - 10.0f);
                };
                sink->BeginFigure(D2D1::Point2F(startX, yVal(snap.network.uploadHistoryKBps[0])), D2D1_FIGURE_BEGIN_HOLLOW);
                for (size_t i = 1; i < ulCount; ++i) {
                    sink->AddLine(D2D1::Point2F(startX + static_cast<float>(i) * stepX, yVal(snap.network.uploadHistoryKBps[i])));
                }
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->Close();
                renderTarget_->DrawGeometry(ulGeo.Get(), brushAmber_.Get(), 1.8f);
            }
        }
    }

    void DrawDiskHealthPanel(const D2D1_RECT_F& rect, const SystemSnapshot& snap) {
        std::wstring ioMeta = L"Okuma: " + FmtSpeed(snap.disk.readBytesPerSec) +
                              L"  •  Yazma: " + FmtSpeed(snap.disk.writeBytesPerSec);
        DrawPanelFrame(rect, L"DİSK I/O VE DEPOLAMA SAĞLIĞI", ioMeta);

        float y = rect.top + 38.0f;
        const float left = rect.left + 14.0f;
        const float right = rect.right - 14.0f;
        const float barW = right - left;

        const size_t maxDrives = std::min<size_t>(snap.disk.drives.size(), 4);
        for (size_t i = 0; i < maxDrives; ++i) {
            const auto& d = snap.disk.drives[i];
            std::wstring label = d.rootPath + L" [" + d.volumeLabel + L" / " + d.fileSystem + L"]  " +
                                 FmtBytes(d.usedBytes) + L" / " + FmtBytes(d.totalBytes) +
                                 L"  (" + FmtDouble(d.usedPercent, 1) + L"%)";
            DrawTextStr(label, monoFormat_.Get(), D2D1::RectF(left, y, right, y + 18.0f), brushText_.Get());

            const D2D1_RECT_F track = D2D1::RectF(left, y + 20.0f, right, y + 32.0f);
            renderTarget_->FillRectangle(track, brushBg_.Get());
            renderTarget_->DrawRectangle(track, brushBorderDim_.Get(), 1.0f);

            const float fillW = std::clamp(static_cast<float>(d.usedPercent / 100.0), 0.0f, 1.0f) * (barW - 2.0f);
            ID2D1SolidColorBrush* barBrush = d.usedPercent >= 88.0 ? brushRed_.Get() : (d.usedPercent >= 75.0 ? brushAmber_.Get() : brushGold_.Get());
            renderTarget_->FillRectangle(D2D1::RectF(left + 1.0f, y + 21.0f, left + 1.0f + fillW, y + 31.0f), barBrush);

            y += 42.0f;
        }
    }

    void DrawBottomConsolePanel(const D2D1_RECT_F& rect, const SystemSnapshot& snap) {
        DrawPanelFrame(rect, L"MÜHENDİSLİK KONSOLU: CANLI İŞLEMLER & AĞ GECİKMESİ");

        // Tab buttons inside bottom panel header area
        DrawButton(HitButton{
            D2D1::RectF(rect.left + 14.0f, rect.top + 36.0f, rect.left + 210.0f, rect.top + 64.0f),
            BTN_TAB_PROCESSES,
            L"İlk 15 İşlem Yöneticisi",
            true,
            activeBottomTab_ == 0,
            false
        });
        DrawButton(HitButton{
            D2D1::RectF(rect.left + 220.0f, rect.top + 36.0f, rect.left + 420.0f, rect.top + 64.0f),
            BTN_TAB_PING,
            L"ICMP Ping & DNS Konsolu",
            true,
            activeBottomTab_ == 1,
            false
        });

        if (activeBottomTab_ == 0) {
            DrawButton(HitButton{
                D2D1::RectF(rect.right - 230.0f, rect.top + 36.0f, rect.right - 14.0f, rect.top + 64.0f),
                BTN_TERMINATE_PROC,
                L"Seçili İşlemi Sonlandır",
                selectedPid_ != 0,
                false,
                true
            });

            // Table Header
            const float tblL = rect.left + 14.0f;
            const float tblR = rect.right - 14.0f;
            float rowY = rect.top + 72.0f;
            renderTarget_->FillRectangle(D2D1::RectF(tblL, rowY, tblR, rowY + 22.0f), brushPanelAlt_.Get());
            DrawTextStr(L"PID", monoFormat_.Get(), D2D1::RectF(tblL + 8.0f, rowY + 3.0f, tblL + 90.0f, rowY + 21.0f), brushGold_.Get());
            DrawTextStr(L"UYGULAMA / İŞLEM ADI", monoFormat_.Get(), D2D1::RectF(tblL + 96.0f, rowY + 3.0f, tblL + 460.0f, rowY + 21.0f), brushGold_.Get());
            DrawTextStr(L"CPU %", monoFormat_.Get(), D2D1::RectF(tblL + 470.0f, rowY + 3.0f, tblL + 580.0f, rowY + 21.0f), brushGold_.Get());
            DrawTextStr(L"WORKING SET RAM", monoFormat_.Get(), D2D1::RectF(tblL + 590.0f, rowY + 3.0f, tblL + 770.0f, rowY + 21.0f), brushGold_.Get());
            DrawTextStr(L"THREADS", monoFormat_.Get(), D2D1::RectF(tblL + 780.0f, rowY + 3.0f, tblR - 10.0f, rowY + 21.0f), brushGold_.Get());

            rowY += 24.0f;
            const float rowH = 19.0f;
            const size_t maxRows = std::min<size_t>(snap.topProcesses.size(), 15);
            for (size_t i = 0; i < maxRows && (rowY + rowH) < (rect.bottom - 6.0f); ++i) {
                const auto& p = snap.topProcesses[i];
                const D2D1_RECT_F rRect = D2D1::RectF(tblL, rowY, tblR, rowY + rowH);
                const bool isSelected = (p.pid == selectedPid_);
                if (isSelected) {
                    renderTarget_->FillRectangle(rRect, brushGoldFill_.Get());
                    renderTarget_->DrawRectangle(rRect, brushGold_.Get(), 1.0f);
                } else if (i % 2 == 1) {
                    renderTarget_->FillRectangle(rRect, brushBg_.Get());
                }

                ID2D1SolidColorBrush* rowBrush = isSelected ? brushGold_.Get() : brushText_.Get();
                DrawTextStr(std::to_wstring(p.pid), monoFormat_.Get(), D2D1::RectF(tblL + 8.0f, rowY + 2.0f, tblL + 90.0f, rowY + rowH), rowBrush);
                DrawTextStr(p.name, monoFormat_.Get(), D2D1::RectF(tblL + 96.0f, rowY + 2.0f, tblL + 460.0f, rowY + rowH), rowBrush);
                DrawTextStr(FmtDouble(p.cpuPercent, 1) + L" %", monoFormat_.Get(), D2D1::RectF(tblL + 470.0f, rowY + 2.0f, tblL + 580.0f, rowY + rowH), p.cpuPercent > 15.0 ? brushAmber_.Get() : brushGreen_.Get());
                DrawTextStr(FmtBytes(p.workingSetBytes), monoFormat_.Get(), D2D1::RectF(tblL + 590.0f, rowY + 2.0f, tblL + 770.0f, rowY + rowH), rowBrush);
                DrawTextStr(std::to_wstring(p.threadCount), monoFormat_.Get(), D2D1::RectF(tblL + 780.0f, rowY + 2.0f, tblR - 10.0f, rowY + rowH), brushTextMuted_.Get());

                processRows_.push_back(ProcessRowHit{rRect, p.pid, p.name});
                rowY += rowH;
            }
        } else {
            // Ping & DNS Console Tab
            std::vector<PingTargetResult> pings;
            bool running = false;
            {
                std::lock_guard<std::mutex> lock(pingMutex_);
                pings = pingResults_;
                running = pingRunning_;
            }

            const float tblL = rect.left + 14.0f;
            const float tblR = rect.right - 14.0f;
            float rowY = rect.top + 76.0f;

            if (pings.empty() && !running) {
                DrawTextStr(
                    L"Gerçek ICMP Ping ve DNS çözümleme testi başlatmak için yukarıdaki 'Ping Testi' butonuna tıklayın.",
                    headerFormat_.Get(),
                    D2D1::RectF(tblL, rowY + 20.0f, tblR, rowY + 60.0f),
                    brushTextMuted_.Get()
                );
            } else {
                renderTarget_->FillRectangle(D2D1::RectF(tblL, rowY, tblR, rowY + 24.0f), brushPanelAlt_.Get());
                DrawTextStr(L"HEDEF SUNUCU", monoFormat_.Get(), D2D1::RectF(tblL + 8.0f, rowY + 4.0f, tblL + 240.0f, rowY + 22.0f), brushGold_.Get());
                DrawTextStr(L"ÇÖZÜMLENEN IP", monoFormat_.Get(), D2D1::RectF(tblL + 245.0f, rowY + 4.0f, tblL + 400.0f, rowY + 22.0f), brushGold_.Get());
                DrawTextStr(L"ORT. PİNG", monoFormat_.Get(), D2D1::RectF(tblL + 405.0f, rowY + 4.0f, tblL + 510.0f, rowY + 22.0f), brushGold_.Get());
                DrawTextStr(L"JITTER", monoFormat_.Get(), D2D1::RectF(tblL + 515.0f, rowY + 4.0f, tblL + 605.0f, rowY + 22.0f), brushGold_.Get());
                DrawTextStr(L"DNS", monoFormat_.Get(), D2D1::RectF(tblL + 610.0f, rowY + 4.0f, tblL + 700.0f, rowY + 22.0f), brushGold_.Get());
                DrawTextStr(L"KAYIP / DURUM", monoFormat_.Get(), D2D1::RectF(tblL + 705.0f, rowY + 4.0f, tblR - 8.0f, rowY + 22.0f), brushGold_.Get());

                rowY += 28.0f;
                for (const auto& p : pings) {
                    renderTarget_->FillRectangle(D2D1::RectF(tblL, rowY, tblR, rowY + 26.0f), brushBg_.Get());
                    renderTarget_->DrawRectangle(D2D1::RectF(tblL, rowY, tblR, rowY + 26.0f), brushBorderDim_.Get(), 1.0f);

                    DrawTextStr(p.label + L" (" + p.host + L")", monoFormat_.Get(), D2D1::RectF(tblL + 8.0f, rowY + 5.0f, tblL + 240.0f, rowY + 24.0f), brushText_.Get());
                    DrawTextStr(p.resolvedIp, monoFormat_.Get(), D2D1::RectF(tblL + 245.0f, rowY + 5.0f, tblL + 400.0f, rowY + 24.0f), brushTextMuted_.Get());
                    DrawTextStr(p.reachable ? (std::to_wstring(p.avgLatencyMs) + L" ms") : L"--", monoFormat_.Get(), D2D1::RectF(tblL + 405.0f, rowY + 5.0f, tblL + 510.0f, rowY + 24.0f), p.reachable ? brushGreen_.Get() : brushRed_.Get());
                    DrawTextStr(p.reachable ? (std::to_wstring(p.jitterMs) + L" ms") : L"--", monoFormat_.Get(), D2D1::RectF(tblL + 515.0f, rowY + 5.0f, tblL + 605.0f, rowY + 24.0f), brushText_.Get());
                    DrawTextStr(FmtDouble(p.dnsLookupMs, 1) + L" ms", monoFormat_.Get(), D2D1::RectF(tblL + 610.0f, rowY + 5.0f, tblL + 700.0f, rowY + 24.0f), brushText_.Get());
                    DrawTextStr(FmtDouble(p.packetLossPercent, 0) + L"%  •  " + p.stabilityRating, monoFormat_.Get(), D2D1::RectF(tblL + 705.0f, rowY + 5.0f, tblR - 8.0f, rowY + 24.0f), p.reachable ? brushGreen_.Get() : brushAmber_.Get());
                    rowY += 30.0f;
                }
            }
        }
    }

    void RenderSplashScreen(const D2D1_SIZE_F& sz) {
        renderTarget_->Clear(D2D1::ColorF(0x121417));
        const float cx = sz.width * 0.5f;
        const float cy = sz.height * 0.5f;

        const D2D1_RECT_F frame = D2D1::RectF(cx - 320.0f, cy - 110.0f, cx + 320.0f, cy + 110.0f);
        renderTarget_->FillRectangle(frame, brushPanel_.Get());
        renderTarget_->DrawRectangle(frame, brushGold_.Get(), 1.5f);

        DrawTextStr(
            L"ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0",
            splashTitleFormat_.Get(),
            D2D1::RectF(cx - 300.0f, cy - 68.0f, cx + 300.0f, cy - 12.0f),
            brushGold_.Get()
        );

        if (headerFormat_) {
            headerFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            DrawTextStr(
                L"Kişisel Donanım ve Sistem Telemetri Merkezi  •  Yapımcı & Baş Mimar: Enes Öztürk",
                headerFormat_.Get(),
                D2D1::RectF(cx - 300.0f, cy + 2.0f, cx + 300.0f, cy + 32.0f),
                brushText_.Get()
            );
            DrawTextStr(
                L"Windows Çekirdeği & Direct2D Donanım Hızlandırma Başlatılıyor...",
                headerFormat_.Get(),
                D2D1::RectF(cx - 300.0f, cy + 44.0f, cx + 300.0f, cy + 72.0f),
                brushGreen_.Get()
            );
            headerFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        }
    }

    void RenderModals(const D2D1_SIZE_F& sz) {
        if (!showAboutModal_ && !showTerminateModal_) {
            return;
        }
        renderTarget_->FillRectangle(D2D1::RectF(0.0f, 0.0f, sz.width, sz.height), brushOverlay_.Get());

        const float cx = sz.width * 0.5f;
        const float cy = sz.height * 0.5f;

        if (showTerminateModal_) {
            const D2D1_RECT_F box = D2D1::RectF(cx - 260.0f, cy - 105.0f, cx + 260.0f, cy + 105.0f);
            renderTarget_->FillRectangle(box, brushPanel_.Get());
            renderTarget_->DrawRectangle(box, brushRed_.Get(), 1.5f);

            DrawTextStr(
                L"İŞLEM SONLANDIRMA ONAYI",
                titleFormat_.Get(),
                D2D1::RectF(box.left + 20.0f, box.top + 18.0f, box.right - 20.0f, box.top + 48.0f),
                brushRed_.Get()
            );

            std::wstring msg = L"Seçili işlem: " + selectedProcessName_ + L" (PID " + std::to_wstring(selectedPid_) +
                               L")\nBu işlemi TerminateProcess ile sonlandırmak istediğinize emin misiniz?";
            DrawTextStr(msg, headerFormat_.Get(), D2D1::RectF(box.left + 20.0f, box.top + 58.0f, box.right - 20.0f, box.top + 128.0f), brushText_.Get());

            DrawButton(HitButton{D2D1::RectF(box.right - 250.0f, box.bottom - 52.0f, box.right - 135.0f, box.bottom - 18.0f), BTN_MODAL_CANCEL, L"İptal", true, false, false});
            DrawButton(HitButton{D2D1::RectF(box.right - 125.0f, box.bottom - 52.0f, box.right - 20.0f, box.bottom - 18.0f), BTN_MODAL_CONFIRM, L"Sonlandır", true, false, true});
        } else if (showAboutModal_) {
            const D2D1_RECT_F box = D2D1::RectF(cx - 310.0f, cy - 140.0f, cx + 310.0f, cy + 140.0f);
            renderTarget_->FillRectangle(box, brushPanel_.Get());
            renderTarget_->DrawRectangle(box, brushGold_.Get(), 1.5f);

            DrawTextStr(
                L"ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0",
                titleFormat_.Get(),
                D2D1::RectF(box.left + 22.0f, box.top + 20.0f, box.right - 22.0f, box.top + 52.0f),
                brushGold_.Get()
            );

            std::wstring aboutText =
                L"Yapımcı, Baş Mimar & Tek Sahibi: Enes Öztürk\n"
                L"Hedef Platform: Windows 10 / 11 (x64 Native)\n"
                L"Mimari: Saf C++20, Direct2D + DirectWrite, Windows API, PDH, ICMP & RAII\n\n"
                L"Bu yazılım sıfır dış bağımlılıkla doğrudan Windows çekirdek telemetrisini okur:\n"
                L"GetSystemTimes, NtQuerySystemInformation, GlobalMemoryStatusEx, GetIfTable2,\n"
                L"PDH PhysicalDisk sayaçları, EmptyWorkingSet ve IcmpSendEcho.";
            DrawTextStr(aboutText, headerFormat_.Get(), D2D1::RectF(box.left + 22.0f, box.top + 62.0f, box.right - 22.0f, box.bottom - 65.0f), brushText_.Get());

            DrawButton(HitButton{D2D1::RectF(box.right - 140.0f, box.bottom - 52.0f, box.right - 22.0f, box.bottom - 18.0f), BTN_ABOUT_CLOSE, L"Kapat", true, true, false});
        }
    }

    void Render() {
        if (!EnsureDeviceResources()) {
            return;
        }

        buttons_.clear();
        processRows_.clear();

        renderTarget_->BeginDraw();
        const D2D1_SIZE_F sz = renderTarget_->GetSize();

        if (::GetTickCount64() - startTickMs_ < 1400ULL) {
            RenderSplashScreen(sz);
            if (renderTarget_->EndDraw() == D2DERR_RECREATE_TARGET) {
                DiscardDeviceResources();
            }
            return;
        }

        renderTarget_->Clear(D2D1::ColorF(0x121417));
        const SystemSnapshot& snap = monitor_.GetSnapshot();

        // 1. Top Header Bar (54px)
        const D2D1_RECT_F headerRect = D2D1::RectF(0.0f, 0.0f, sz.width, 54.0f);
        renderTarget_->FillRectangle(headerRect, brushPanel_.Get());
        renderTarget_->DrawLine(D2D1::Point2F(0.0f, 54.0f), D2D1::Point2F(sz.width, 54.0f), brushGold_.Get(), 1.5f);

        DrawTextStr(
            L"ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0",
            titleFormat_.Get(),
            D2D1::RectF(16.0f, 8.0f, 520.0f, 32.0f),
            brushGold_.Get()
        );
        DrawTextStr(
            snap.computerName + L"  •  " + snap.osVersionString + L"  •  Çalışma Süresi: " + FmtUptime(snap.uptimeSeconds),
            smallFormat_.Get(),
            D2D1::RectF(16.0f, 32.0f, 640.0f, 50.0f),
            brushTextMuted_.Get()
        );

        // Engineering Action Buttons in Header
        const float btnY1 = 10.0f;
        const float btnY2 = 44.0f;
        DrawButton(HitButton{D2D1::RectF(sz.width - 540.0f, btnY1, sz.width - 395.0f, btnY2), BTN_CLEAN_RAM, L"RAM Temizle", true, true, false});
        DrawButton(HitButton{D2D1::RectF(sz.width - 385.0f, btnY1, sz.width - 255.0f, btnY2), BTN_PING_TEST, L"Ping Testi", true, false, false});
        DrawButton(HitButton{D2D1::RectF(sz.width - 245.0f, btnY1, sz.width - 115.0f, btnY2), BTN_EXPORT_REPORT, L"Rapor Kaydet", true, false, false});
        DrawButton(HitButton{D2D1::RectF(sz.width - 105.0f, btnY1, sz.width - 14.0f, btnY2), BTN_ABOUT, L"Hakkında", true, false, false});

        // Optional status notification ribbon
        const auto [bannerMsg, bannerWarn] = GetStatusBanner();
        float contentTop = 66.0f;
        if (!bannerMsg.empty()) {
            const D2D1_RECT_F banner = D2D1::RectF(14.0f, 62.0f, sz.width - 14.0f, 88.0f);
            renderTarget_->FillRectangle(banner, brushPanelAlt_.Get());
            renderTarget_->DrawRectangle(banner, bannerWarn ? brushAmber_.Get() : brushGreen_.Get(), 1.0f);
            DrawTextStr(
                bannerMsg,
                monoFormat_.Get(),
                D2D1::RectF(24.0f, 67.0f, sz.width - 24.0f, 86.0f),
                bannerWarn ? brushAmber_.Get() : brushGreen_.Get()
            );
            contentTop = 96.0f;
        }

        // 2. Main Telemetry Grid Layout
        const float footerH = 28.0f;
        const float availH = sz.height - contentTop - footerH - 12.0f;
        const float topRowH = std::max(270.0f, availH * 0.44f);
        const float midRowH = std::max(185.0f, availH * 0.25f);
        const float botRowH = std::max(170.0f, availH - topRowH - midRowH - 20.0f);

        const float leftW = (sz.width - 38.0f) * 0.67f;
        const float rightX = 14.0f + leftW + 10.0f;

        // Top Row: CPU Oscilloscope (Left) + Analog-Digital RAM Dial (Right)
        DrawCpuOscilloscopePanel(D2D1::RectF(14.0f, contentTop, 14.0f + leftW, contentTop + topRowH), snap);
        DrawRamDialPanel(D2D1::RectF(rightX, contentTop, sz.width - 14.0f, contentTop + topRowH), snap);

        // Middle Row: Network Spectrum Analyzer (Left) + Disk Health & I/O (Right)
        const float midTop = contentTop + topRowH + 10.0f;
        const float halfW = (sz.width - 38.0f) * 0.5f;
        DrawNetworkSpectrumPanel(D2D1::RectF(14.0f, midTop, 14.0f + halfW, midTop + midRowH), snap);
        DrawDiskHealthPanel(D2D1::RectF(14.0f + halfW + 10.0f, midTop, sz.width - 14.0f, midTop + midRowH), snap);

        // Bottom Row: Process Manager & Ping Console
        const float botTop = midTop + midRowH + 10.0f;
        DrawBottomConsolePanel(D2D1::RectF(14.0f, botTop, sz.width - 14.0f, botTop + botRowH), snap);

        // 3. Pinned Footer Signature
        const float footerTop = sz.height - footerH;
        renderTarget_->FillRectangle(D2D1::RectF(0.0f, footerTop, sz.width, sz.height), brushPanel_.Get());
        renderTarget_->DrawLine(D2D1::Point2F(0.0f, footerTop), D2D1::Point2F(sz.width, footerTop), brushBorderDim_.Get(), 1.0f);
        DrawTextStr(
            L"ENES ÖZTÜRK — SYSTEMGUARD PRO v1.0  •  Yapımcı & Baş Mimar: Enes Öztürk  •  Saf C++20 / Direct2D / Windows API Gerçek Zamanlı Telemetri",
            smallFormat_.Get(),
            D2D1::RectF(16.0f, footerTop + 6.0f, sz.width - 16.0f, sz.height - 4.0f),
            brushTextMuted_.Get()
        );

        RenderModals(sz);

        if (renderTarget_->EndDraw() == D2DERR_RECREATE_TARGET) {
            DiscardDeviceResources();
        }
    }

    HINSTANCE hInstance_ = nullptr;
    HWND hwnd_ = nullptr;
    uint64_t startTickMs_ = 0;
    uint64_t lastTelemetryUpdateMs_ = 0;

    SystemMonitor monitor_;
    SystemOptimizer optimizer_;

    ComPtr<ID2D1Factory> d2dFactory_;
    ComPtr<IDWriteFactory> dwriteFactory_;
    ComPtr<ID2D1HwndRenderTarget> renderTarget_;

    ComPtr<IDWriteTextFormat> titleFormat_;
    ComPtr<IDWriteTextFormat> headerFormat_;
    ComPtr<IDWriteTextFormat> monoFormat_;
    ComPtr<IDWriteTextFormat> bigMetricFormat_;
    ComPtr<IDWriteTextFormat> smallFormat_;
    ComPtr<IDWriteTextFormat> splashTitleFormat_;

    ComPtr<ID2D1SolidColorBrush> brushBg_;
    ComPtr<ID2D1SolidColorBrush> brushPanel_;
    ComPtr<ID2D1SolidColorBrush> brushPanelAlt_;
    ComPtr<ID2D1SolidColorBrush> brushBorderDim_;
    ComPtr<ID2D1SolidColorBrush> brushGold_;
    ComPtr<ID2D1SolidColorBrush> brushGreen_;
    ComPtr<ID2D1SolidColorBrush> brushAmber_;
    ComPtr<ID2D1SolidColorBrush> brushRed_;
    ComPtr<ID2D1SolidColorBrush> brushText_;
    ComPtr<ID2D1SolidColorBrush> brushTextMuted_;
    ComPtr<ID2D1SolidColorBrush> brushOverlay_;
    ComPtr<ID2D1SolidColorBrush> brushGreenFill_;
    ComPtr<ID2D1SolidColorBrush> brushAmberFill_;
    ComPtr<ID2D1SolidColorBrush> brushGoldFill_;

    D2D1_POINT_2F mousePos_{};
    std::vector<HitButton> buttons_;
    std::vector<ProcessRowHit> processRows_;

    int activeBottomTab_ = 0;
    uint32_t selectedPid_ = 0;
    std::wstring selectedProcessName_;
    bool showAboutModal_ = false;
    bool showTerminateModal_ = false;

    std::mutex statusMutex_;
    std::wstring statusBanner_;
    bool statusIsWarning_ = false;

    std::mutex pingMutex_;
    std::vector<PingTargetResult> pingResults_;
    bool pingRunning_ = false;
    std::thread pingThread_;
};

} // namespace SystemGuard

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SystemGuard::CoInitGuard comGuard;
    SystemGuard::CockpitApp app(hInstance);
    if (!app.Initialize()) {
        return 1;
    }
    return app.RunMessageLoop();
}
