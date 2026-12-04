#include "prometheus/platform/windows/SelfMonitor.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>

namespace prometheus::platform::windows {

namespace {
uint64_t fileTimeToUint64(const FILETIME& ft) noexcept {
    ULARGE_INTEGER u{};
    u.LowPart  = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return u.QuadPart;
}
} // namespace

struct SelfMonitor::Impl {
    uint32_t logicalCores{1};
    bool     hasPrevSample{false};
    uint64_t prevProcTime100Ns{0};
    std::chrono::steady_clock::time_point prevWallTime{};

    Impl() {
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        logicalCores = std::max<uint32_t>(1u, static_cast<uint32_t>(si.dwNumberOfProcessors));
    }
};

SelfMonitor::SelfMonitor() : impl_(std::make_unique<Impl>()) {}
SelfMonitor::~SelfMonitor() = default;

SelfReading SelfMonitor::sample() const noexcept {
    SelfReading out{};

    const HANDLE proc = GetCurrentProcess();

    // 1. Own private bytes / working set
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(proc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        const SIZE_T bytes = (pmc.PrivateUsage > 0) ? pmc.PrivateUsage : pmc.WorkingSetSize;
        out.privateWsMb = static_cast<float>(static_cast<double>(bytes) / (1024.0 * 1024.0));
        out.memoryValid = true;
    }

    // 2. Own normalized CPU % via GetProcessTimes delta over steady_clock
    FILETIME createFt{}, exitFt{}, kernelFt{}, userFt{};
    if (GetProcessTimes(proc, &createFt, &exitFt, &kernelFt, &userFt)) {
        const uint64_t procNow = fileTimeToUint64(kernelFt) + fileTimeToUint64(userFt);
        const auto wallNow = std::chrono::steady_clock::now();

        if (impl_->hasPrevSample) {
            const double wallSec = std::chrono::duration<double>(wallNow - impl_->prevWallTime).count();
            if (wallSec >= 0.05 && procNow >= impl_->prevProcTime100Ns) {
                const double procSec = static_cast<double>(procNow - impl_->prevProcTime100Ns) * 1e-7;
                const double pct = (procSec / (wallSec * static_cast<double>(impl_->logicalCores))) * 100.0;
                out.cpuPct   = std::clamp(static_cast<float>(pct), 0.0f, 100.0f);
                out.cpuValid = true;
            }
        }

        impl_->prevProcTime100Ns = procNow;
        impl_->prevWallTime      = wallNow;
        impl_->hasPrevSample     = true;
    }

    return out;
}

} // namespace prometheus::platform::windows
