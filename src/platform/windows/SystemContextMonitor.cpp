#include "prometheus/platform/windows/SystemContextMonitor.hpp"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>

namespace prometheus::platform::windows {

namespace {

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool containsIgnoreCase(std::string_view hay, std::string_view needle) noexcept {
    if (hay.size() < needle.size()) return false;
    for (std::size_t i = 0; i <= hay.size() - needle.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

std::string queryForegroundExeBasename(HWND hwnd) noexcept {
    if (!hwnd) return {};
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return {};

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return {};

    char pathBuf[MAX_PATH]{};
    DWORD len = MAX_PATH;
    const BOOL ok = QueryFullProcessImageNameA(hProc, 0, pathBuf, &len);
    CloseHandle(hProc);
    if (!ok || len == 0) return {};

    std::string_view full(pathBuf, len);
    const std::size_t slash = full.find_last_of("\\/");
    if (slash != std::string_view::npos) {
        full = full.substr(slash + 1);
    }
    return std::string(full);
}

common::HostContext classifyForegroundProcess(
    std::string_view exeName,
    bool isFullscreen,
    float gpu3dLoad,
    bool gpuValid) noexcept
{
    if (exeName.empty()) {
        return isFullscreen && gpuValid && gpu3dLoad > 0.35f
            ? common::HostContext::HighIntensity3D
            : common::HostContext::Unknown;
    }

    if (equalsIgnoreCase(exeName, "explorer.exe") ||
        equalsIgnoreCase(exeName, "ShellExperienceHost.exe") ||
        equalsIgnoreCase(exeName, "SearchHost.exe")) {
        return common::HostContext::DesktopIdle;
    }

    if (containsIgnoreCase(exeName, "vlc") ||
        containsIgnoreCase(exeName, "mpv") ||
        containsIgnoreCase(exeName, "potplayer") ||
        containsIgnoreCase(exeName, "netflix") ||
        containsIgnoreCase(exeName, "spotify")) {
        return common::HostContext::MediaPlayback;
    }

    if (containsIgnoreCase(exeName, "blender") ||
        containsIgnoreCase(exeName, "unreal") ||
        containsIgnoreCase(exeName, "unity") ||
        containsIgnoreCase(exeName, "godot")) {
        return common::HostContext::HighIntensity3D;
    }

    if (isFullscreen && gpuValid && gpu3dLoad >= 0.30f) {
        return common::HostContext::HighIntensity3D;
    }
    if (gpuValid && gpu3dLoad >= 0.45f) {
        return common::HostContext::HighIntensity3D;
    }

    if (containsIgnoreCase(exeName, "code") ||
        containsIgnoreCase(exeName, "devenv") ||
        containsIgnoreCase(exeName, "clion") ||
        containsIgnoreCase(exeName, "rider") ||
        containsIgnoreCase(exeName, "terminal") ||
        containsIgnoreCase(exeName, "powershell") ||
        containsIgnoreCase(exeName, "cmd.exe") ||
        containsIgnoreCase(exeName, "chrome") ||
        containsIgnoreCase(exeName, "msedge") ||
        containsIgnoreCase(exeName, "firefox") ||
        containsIgnoreCase(exeName, "obsidian")) {
        return common::HostContext::Productivity;
    }

    return common::HostContext::Unknown;
}

} // namespace

struct SystemContextMonitor::Impl {
    float smoothedCadence{0.0f};
    std::chrono::steady_clock::time_point prevSampleTime{std::chrono::steady_clock::now()};
};

SystemContextMonitor::SystemContextMonitor() : impl_(std::make_unique<Impl>()) {}
SystemContextMonitor::~SystemContextMonitor() = default;

SystemContextReading SystemContextMonitor::sample(float gpu3dLoad, bool gpuValid) const noexcept {
    SystemContextReading out{};

    // 1. Battery & Power status
    SYSTEM_POWER_STATUS sps{};
    if (GetSystemPowerStatus(&sps)) {
        // 128 = No system battery; 255 = Unknown status
        if ((sps.BatteryFlag & 128) == 0 && sps.BatteryFlag != 255 && sps.BatteryLifePercent <= 100) {
            common::HostObservation::BatteryInfo bat{};
            bat.level          = std::clamp(static_cast<float>(sps.BatteryLifePercent) / 100.0f, 0.0f, 1.0f);
            bat.is_discharging = (sps.ACLineStatus == 0);
            bat.is_low_battery = bat.is_discharging && ((sps.BatteryFlag & 4) != 0 || bat.level <= 0.15f);
            bat.battery_saver  = (sps.SystemStatusFlag == 1);
            out.battery        = bat;
        }
    }

    // 2. Last user input idle time & burst cadence
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::clamp(
        std::chrono::duration<float>(now - impl_->prevSampleTime).count(), 0.01f, 10.0f);
    impl_->prevSampleTime = now;

    LASTINPUTINFO lii{};
    lii.cbSize = sizeof(lii);
    if (GetLastInputInfo(&lii)) {
        const DWORD nowTick = GetTickCount();
        const DWORD elapsedMs = nowTick - lii.dwTime; // unsigned wrap-safe delta
        const float idleSec = static_cast<float>(elapsedMs) / 1000.0f;
        out.userIdleSeconds = std::max(0.0f, idleSec);
        out.userIdleValid   = true;
        out.isUserActive    = (idleSec < 5.0f);

        const float instantBurst = (idleSec < 1.2f) ? 1.0f : (idleSec < 4.0f ? 0.4f : 0.0f);
        const float alpha = 1.0f - std::exp(-dt / 4.0f);
        impl_->smoothedCadence = std::clamp(
            impl_->smoothedCadence + alpha * (instantBurst - impl_->smoothedCadence),
            0.0f, 1.0f);
        out.inputCadence      = impl_->smoothedCadence;
        out.inputCadenceValid = true;
    }

    // 3. Fullscreen occlusion & coarse foreground classification
    QUERY_USER_NOTIFICATION_STATE quns = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&quns))) {
        if (quns == QUNS_RUNNING_D3D_FULL_SCREEN) {
            out.isFullscreenExclusive = true;
            out.isFullscreenAny       = true;
        } else if (quns == QUNS_BUSY) {
            out.isFullscreenAny = true;
        }
    }

    HWND fg = GetForegroundWindow();
    if (fg) {
        // Check borderless fullscreen cover against monitor dimensions
        HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        RECT wr{};
        if (mon && GetMonitorInfoA(mon, &mi) && GetWindowRect(fg, &wr)) {
            const LONG mw = mi.rcMonitor.right - mi.rcMonitor.left;
            const LONG mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
            const LONG ww = wr.right - wr.left;
            const LONG wh = wr.bottom - wr.top;
            // Ignore shell desktop window covering monitor
            const std::string exeName = queryForegroundExeBasename(fg);
            if (!equalsIgnoreCase(exeName, "explorer.exe") &&
                ww >= mw - 2 && wh >= mh - 2 &&
                wr.left <= mi.rcMonitor.left + 2 && wr.top <= mi.rcMonitor.top + 2) {
                out.isFullscreenAny = true;
            }
            out.foregroundContext = classifyForegroundProcess(
                exeName, out.isFullscreenAny, gpu3dLoad, gpuValid);
        }
    }

    if (out.isFullscreenExclusive && out.foregroundContext == common::HostContext::Unknown) {
        out.foregroundContext = common::HostContext::HighIntensity3D;
    }

    return out;
}

} // namespace prometheus::platform::windows
