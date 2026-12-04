#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace prometheus::common {

/**
 * @brief Explicit sensor reading with validity separation (missing != 0.0).
 */
template <typename T>
struct Metric {
    T    value{};
    bool valid{false};
};

/**
 * @brief Coarse, privacy-safe classification of the host's foreground activity.
 */
enum class HostContext : uint8_t {
    Unknown         = 0,
    DesktopIdle     = 1,
    Productivity    = 2,
    MediaPlayback   = 3,
    HighIntensity3D = 4
};

/**
 * @brief Multi-dimensional host telemetry observation (kContractVersion = 3).
 *
 * Uses std::chrono::steady_clock timestamps exclusively.
 * Optional hardware telemetry remains std::nullopt when unavailable.
 */
struct HostObservation {
    std::chrono::steady_clock::time_point timestamp{std::chrono::steady_clock::now()};

    // Primary host compute & memory contention [0.0f, 1.0f]
    Metric<float> cpu_load{};
    Metric<float> ram_commit_ratio{};
    Metric<float> page_fault_rate_norm{};

    // Self-overhead monitoring (prevents self-induced host degradation)
    Metric<float> self_cpu_pct{};        // Normalized process CPU % [0.0f, 100.0f]
    Metric<float> self_private_ws_mb{};  // Private working set in MB

    // Optional GPU telemetry (PDH / DXGI)
    struct GpuInfo {
        float engine_3d_load{0.0f};      // [0.0f, 1.0f]
        float engine_compute_load{0.0f}; // [0.0f, 1.0f]
        float vram_pressure{0.0f};       // [0.0f, 1.0f]
    };
    std::optional<GpuInfo> gpu{std::nullopt};

    // Optional battery telemetry
    struct BatteryInfo {
        float level{1.0f};               // [0.0f, 1.0f]
        bool  is_discharging{false};
        bool  is_low_battery{false};
        bool  battery_saver{false};
    };
    std::optional<BatteryInfo> battery{std::nullopt};

    // Optional thermal telemetry
    struct ThermalInfo {
        float thermal_headroom{1.0f};    // [0.0f, 1.0f], 0.0 = throttling
        bool  is_throttling{false};
    };
    std::optional<ThermalInfo> thermal{std::nullopt};

    // Privacy-safe interaction cadence & fullscreen occlusion
    Metric<float> user_idle_seconds{};
    Metric<float> input_cadence{};       // [0.0f, 1.0f] recent input activity intensity
    bool          is_user_active{false};
    bool          is_fullscreen_exclusive{false};
    bool          is_fullscreen_any{false};
    HostContext   foreground_context{HostContext::Unknown};
};

/**
 * @brief 4-dimensional ecological umwelt extracted from HostObservation.
 */
struct EcologicalSignals {
    float       threat_pressure{0.0f};       // [0.0f, 1.0f] contention / thermal / self-cost
    float       kinetic_intensity{0.0f};     // [0.0f, 1.0f] healthy high-flux 3D/user engagement
    float       nutrient_availability{0.5f}; // [0.0f, 1.0f] safe headroom & calm flux
    float       novelty{0.0f};               // [0.0f, 1.0f] change relative to learned baseline
    bool        is_fresh{false};
    HostContext active_context{HostContext::Unknown};
};

} // namespace prometheus::common
