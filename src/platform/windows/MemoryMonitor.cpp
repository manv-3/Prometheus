#include "prometheus/platform/windows/MemoryMonitor.hpp"

#include <windows.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <memory>

namespace prometheus::platform::windows {

namespace {
constexpr double kThrashPagesPerSecCeiling = 500.0; // initial, to be tuned
}

struct MemoryMonitor::Impl {
    PDH_HQUERY   query{nullptr};
    PDH_HCOUNTER pageCounter{nullptr};
    bool         pdhReady{false};
    bool         firstPdhCall{true};

    Impl() {
        if (PdhOpenQueryA(nullptr, 0, &query) != ERROR_SUCCESS) {
            query = nullptr;
            return;
        }
        if (PdhAddEnglishCounterA(query, "\\Memory\\Pages Input/sec", 0, &pageCounter) != ERROR_SUCCESS) {
            PdhCloseQuery(query);
            query = nullptr;
            pageCounter = nullptr;
            return;
        }
        pdhReady = true;
    }

    ~Impl() {
        if (query) {
            PdhCloseQuery(query);
            query = nullptr;
        }
    }
};

MemoryMonitor::MemoryMonitor() : impl_(std::make_unique<Impl>()) {}
MemoryMonitor::~MemoryMonitor() = default;

MemoryReading MemoryMonitor::sample() const noexcept {
    MemoryReading out{};

    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status) && status.ullTotalPhys > 0) {
        const double frac = 1.0 - (static_cast<double>(status.ullAvailPhys) /
                                   static_cast<double>(status.ullTotalPhys));
        const double availMb = static_cast<double>(status.ullAvailPhys) / (1024.0 * 1024.0);
        out.usageFraction  = std::clamp(static_cast<float>(frac), 0.0f, 1.0f);
        out.usageValid     = true;
        out.availableMB    = static_cast<float>(std::max(0.0, availMb));
        out.availableValid = true;
    }

    PERFORMANCE_INFORMATION perf{};
    perf.cb = sizeof(perf);
    if (GetPerformanceInfo(&perf, sizeof(perf)) && perf.CommitLimit > 0) {
        const double ratio = static_cast<double>(perf.CommitTotal) /
                             static_cast<double>(perf.CommitLimit);
        out.commitRatio = std::clamp(static_cast<float>(ratio), 0.0f, 1.0f);
        out.commitValid = true;
    } else if (out.usageValid) {
        out.commitRatio = out.usageFraction;
        out.commitValid = true;
    }

    if (impl_->pdhReady && impl_->query && impl_->pageCounter) {
        if (PdhCollectQueryData(impl_->query) == ERROR_SUCCESS) {
            if (impl_->firstPdhCall) {
                impl_->firstPdhCall = false;
            } else {
                PDH_FMT_COUNTERVALUE val{};
                if (PdhGetFormattedCounterValue(impl_->pageCounter, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS &&
                    (val.CStatus & 0x80000000u) == 0u) {
                    const double norm = std::max(0.0, val.doubleValue) / kThrashPagesPerSecCeiling;
                    out.pageFaultRateNorm = std::clamp(static_cast<float>(norm), 0.0f, 1.0f);
                    out.pageFaultValid = true;
                }
            }
        }
    }

    return out;
}

} // namespace prometheus::platform::windows
