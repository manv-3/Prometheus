#pragma once

#include "ComputeBudget.hpp"
#include "HostObservation.hpp"
#include "OrganismState.hpp"
#include <array>
#include <cstdint>

namespace prometheus::common {

enum class TelemetrySource : uint8_t { Real = 0, Synthetic = 1 };

/**
 * @brief Compact immutable particle payload copied into OrganismSnapshot
 *        so Qt Scene Graph can batch-draw actual C++ ParticleSystem coordinates.
 */
struct RenderParticle {
    float   x{0.0f};    // Normalized [-1, 1]
    float   y{0.0f};    // Normalized [-1, 1]
    float   life{0.0f}; // [0, 1]
    float   size{0.0f}; // [0, 1]
    uint8_t kind{0};    // Visual hint (0=ambient, 1=forage, 2=overdrive, 3=stress)
};

/**
 * @brief Immutable snapshot of the organism and host at a single point in time.
 *
 * Published once per simulation tick; never mutated after publication.
 */
struct OrganismSnapshot {
    uint64_t          sequence{0};
    HostObservation   observation{};
    EcologicalSignals ecology{};
    OrganismState     state{};
    MorphologyParams  morph_params{};
    ComputeBudget     budget{};

    float             sim_time_seconds{0.0f};
    uint32_t          active_particles{0};
    std::array<RenderParticle, ComputeBudget::HARD_MAX_PARTICLES> particles{};
    float             measured_sim_hz{0.0f};

    TelemetrySource   telemetry_source{TelemetrySource::Real};
    bool              dormant{false};
    bool              stealth{false};
};

static constexpr int kContractVersion = 3;

} // namespace prometheus::common
