#pragma once

#include "prometheus/sensory/SensoryProvider.hpp"
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace prometheus::sensory {

/**
 * @brief Scripted SensoryProvider for deterministic tests, demos, and benchmarks.
 *
 * Available curves:
 *   steady-low, ramp-up, spike, plateau-high, ramp-down,
 *   noisy-around-threshold, stale, dropout,
 *   gaming-surge, gaming-stealth, memory-leak, nocturnal-idle, gpu-missing
 */
class SyntheticProvider final : public SensoryProvider {
public:
    explicit SyntheticProvider(std::string curveName = "steady-low");

    [[nodiscard]] common::HostObservation latest() const override;

    void advance() noexcept;

    [[nodiscard]] std::size_t frameIndex() const noexcept { return index_; }

    [[nodiscard]] static std::vector<common::HostObservation> buildCurve(std::string_view curveName);

private:
    std::vector<common::HostObservation> sequence_;
    std::size_t index_{0};
};

} // namespace prometheus::sensory
