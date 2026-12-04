#pragma once

#include "prometheus/common/ComputeBudget.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <array>
#include <cstdint>

namespace prometheus::body {

static constexpr uint32_t kMaxParticles = common::ComputeBudget::HARD_MAX_PARTICLES;

struct Particle {
    float   x{0.0f}, y{0.0f};
    float   vx{0.0f}, vy{0.0f};
    float   life{1.0f};
    float   size{1.0f};
    uint8_t kind{0}; // 0=ambient, 1=forage, 2=overdrive, 3=stress
    bool    active{false};
};

/**
 * @brief Fixed-capacity particle pool with ecological emission & kinematics.
 */
class ParticleSystem {
public:
    ParticleSystem() noexcept;

    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;

    /// Legacy kinematics-only update (preserves deterministic pool tests).
    void update(const common::ComputeBudget& budget, float dt) noexcept;

    /// Ecological update: emits & steers particles by Behaviour and arousal inside budget.
    void updateEcological(
        const common::ComputeBudget& budget,
        common::Behaviour behaviour,
        float arousal,
        float dt) noexcept;

    Particle* activate() noexcept;
    void deactivate(uint32_t index) noexcept;
    void trimToLimit(uint32_t limit) noexcept;

    [[nodiscard]] uint32_t activeCount() const noexcept { return activeCount_; }
    [[nodiscard]] uint32_t capacity() const noexcept { return kMaxParticles; }
    [[nodiscard]] const Particle* data() const noexcept { return pool_.data(); }

private:
    float nextDeterministicRand() noexcept;

    std::array<Particle, kMaxParticles> pool_{};
    uint32_t activeCount_{0};
    uint32_t rngState_{0x9E3779B9u};
    float    emitAccum_{0.0f};
};

} // namespace prometheus::body
