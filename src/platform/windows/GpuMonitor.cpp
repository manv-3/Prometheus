#include "prometheus/platform/windows/GpuMonitor.hpp"

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <dxgi1_4.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

namespace prometheus::platform::windows {

namespace {

bool containsCaseInsensitive(const char* haystack, std::string_view needle) noexcept {
    if (!haystack || needle.empty()) return false;
    const std::string_view h(haystack);
    if (h.size() < needle.size()) return false;
    for (std::size_t i = 0; i <= h.size() - needle.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(h[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

} // namespace

struct GpuMonitor::Impl {
    // PDH GPU Engine
    PDH_HQUERY   query{nullptr};
    PDH_HCOUNTER gpuCounter{nullptr};
    bool         pdhReady{false};
    bool         firstPdhCall{true};
    std::vector<BYTE> pdhBuffer;

    // DXGI VRAM
    HMODULE       dxgiModule{nullptr};
    IDXGIFactory4* dxgiFactory{nullptr};

    Impl() {
        // 1. PDH GPU Engine wildcard counter
        if (PdhOpenQueryA(nullptr, 0, &query) == ERROR_SUCCESS) {
            if (PdhAddEnglishCounterA(query, "\\GPU Engine(*)\\Utilization Percentage", 0, &gpuCounter) == ERROR_SUCCESS) {
                pdhReady = true;
                pdhBuffer.resize(16384);
            } else {
                PdhCloseQuery(query);
                query = nullptr;
                gpuCounter = nullptr;
            }
        }

        // 2. Optional DXGI 1.4 factory via dynamic load (graceful on headless VMs)
        dxgiModule = LoadLibraryA("dxgi.dll");
        if (dxgiModule) {
            using CreateFactoryFn = HRESULT(WINAPI*)(REFIID, void**);
            auto fn = reinterpret_cast<CreateFactoryFn>(
                reinterpret_cast<void*>(GetProcAddress(dxgiModule, "CreateDXGIFactory1")));
            if (fn) {
                IDXGIFactory4* factory = nullptr;
                if (SUCCEEDED(fn(__uuidof(IDXGIFactory4), reinterpret_cast<void**>(&factory))) && factory) {
                    dxgiFactory = factory;
                }
            }
        }
    }

    ~Impl() {
        if (query) {
            PdhCloseQuery(query);
            query = nullptr;
        }
        if (dxgiFactory) {
            dxgiFactory->Release();
            dxgiFactory = nullptr;
        }
        if (dxgiModule) {
            FreeLibrary(dxgiModule);
            dxgiModule = nullptr;
        }
    }
};

GpuMonitor::GpuMonitor() : impl_(std::make_unique<Impl>()) {}
GpuMonitor::~GpuMonitor() = default;

GpuReading GpuMonitor::sample() const noexcept {
    GpuReading out{};

    // 1. Sample PDH GPU Engine utilization (sum per engine type across processes)
    if (impl_->pdhReady && impl_->query && impl_->gpuCounter) {
        if (PdhCollectQueryData(impl_->query) == ERROR_SUCCESS) {
            if (impl_->firstPdhCall) {
                impl_->firstPdhCall = false;
            } else {
                DWORD bufSize = static_cast<DWORD>(impl_->pdhBuffer.size());
                DWORD itemCount = 0;
                PDH_STATUS status = PdhGetFormattedCounterArrayA(
                    impl_->gpuCounter,
                    PDH_FMT_DOUBLE,
                    &bufSize,
                    &itemCount,
                    reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_A*>(impl_->pdhBuffer.data()));

                if (status == static_cast<PDH_STATUS>(PDH_MORE_DATA) && bufSize > 0 && bufSize <= (4u * 1024u * 1024u)) {
                    impl_->pdhBuffer.resize(bufSize);
                    status = PdhGetFormattedCounterArrayA(
                        impl_->gpuCounter,
                        PDH_FMT_DOUBLE,
                        &bufSize,
                        &itemCount,
                        reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_A*>(impl_->pdhBuffer.data()));
                }

                if (status == ERROR_SUCCESS && itemCount > 0) {
                    const auto* items = reinterpret_cast<const PDH_FMT_COUNTERVALUE_ITEM_A*>(impl_->pdhBuffer.data());
                    double sum3d = 0.0;
                    double sumCompute = 0.0;
                    bool sawAny = false;

                    for (DWORD i = 0; i < itemCount; ++i) {
                        if ((items[i].FmtValue.CStatus & 0x80000000u) != 0u) continue;
                        const double v = std::max(0.0, items[i].FmtValue.doubleValue);
                        sawAny = true;
                        if (containsCaseInsensitive(items[i].szName, "engtype_3D")) {
                            sum3d += v;
                        } else if (containsCaseInsensitive(items[i].szName, "engtype_Compute")) {
                            sumCompute += v;
                        }
                    }

                    if (sawAny) {
                        out.engine3dLoad      = std::clamp(static_cast<float>(sum3d / 100.0), 0.0f, 1.0f);
                        out.engineComputeLoad = std::clamp(static_cast<float>(sumCompute / 100.0), 0.0f, 1.0f);
                        out.loadValid         = true;
                    }
                }
            }
        }
    }

    // 2. Sample DXGI local VRAM pressure (max across non-software hardware adapters)
    if (impl_->dxgiFactory) {
        IDXGIAdapter1* adapter = nullptr;
        float maxVramFrac = 0.0f;
        bool anyAdapter = false;

        for (UINT idx = 0; impl_->dxgiFactory->EnumAdapters1(idx, &adapter) != DXGI_ERROR_NOT_FOUND; ++idx) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0)) {
                IDXGIAdapter3* adapter3 = nullptr;
                if (SUCCEEDED(adapter->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&adapter3))) && adapter3) {
                    DXGI_QUERY_VIDEO_MEMORY_INFO memInfo{};
                    if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memInfo)) &&
                        memInfo.Budget > 0) {
                        const float frac = std::clamp(
                            static_cast<float>(static_cast<double>(memInfo.CurrentUsage) /
                                               static_cast<double>(memInfo.Budget)),
                            0.0f, 1.0f);
                        maxVramFrac = std::max(maxVramFrac, frac);
                        anyAdapter = true;
                    }
                    adapter3->Release();
                }
            }
            adapter->Release();
            adapter = nullptr;
        }

        if (anyAdapter) {
            out.vramPressure = maxVramFrac;
            out.vramValid    = true;
        }
    }

    return out;
}

} // namespace prometheus::platform::windows
