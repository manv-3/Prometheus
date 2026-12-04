#include "prometheus/body/ParticleSystem.hpp"
#include <algorithm>
#include <cmath>

namespace prometheus::body {

ParticleSystem::ParticleSystem() noexcept {
    static_assert(kMaxParticles == common::ComputeBudget::HARD_MAX_PARTICLES,
        "ParticleSystem capacity must equal ComputeBudget::HARD_MAX_PARTICLES");
}

float ParticleSystem::nextDeterministicRand() noexcept {
    // Xorshift32: zero heap alloc, fast, deterministic
    uint32_t x = rngState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

Particle* ParticleSystem::activate() noexcept {
    if (activeCount_ >= kMaxParticles) {
        return nullptr;
    }
    Particle& p = pool_[activeCount_];
    p = Particle{};
    p.active = true;
    ++activeCount_;
    return &p;
}

void ParticleSystem::deactivate(uint32_t index) noexcept {
    if (index >= activeCount_) return;
    if (index != activeCount_ - 1) {
        pool_[index] = pool_[activeCount_ - 1];
    }
    pool_[activeCount_ - 1].active = false;
    --activeCount_;
}

void ParticleSystem::trimToLimit(uint32_t limit) noexcept {
    while (activeCount_ > limit) {
        deactivate(activeCount_ - 1);
    }
}

void ParticleSystem::update(const common::ComputeBudget& budget, float dt) noexcept {
    trimToLimit(budget.max_particles);
    if (dt <= 0.0f || activeCount_ == 0) return;

    const float safeDt = std::min(dt, 0.5f);
    const bool complex = budget.enable_complex_physics;

    uint32_t i = 0;
    while (i < activeCount_) {
        Particle& p = pool_[i];
        p.life -= safeDt * 0.1f;

        if (p.life <= 0.0f) {
            deactivate(i);
            continue;
        }

        p.x += p.vx * safeDt;
        p.y += p.vy * safeDt;

        if (complex) {
            if (p.x >  1.0f) { p.x =  1.0f; p.vx = -p.vx * 0.8f; }
            if (p.x < -1.0f) { p.x = -1.0f; p.vx = -p.vx * 0.8f; }
            if (p.y >  1.0f) { p.y =  1.0f; p.vy = -p.vy * 0.8f; }
            if (p.y < -1.0f) { p.y = -1.0f; p.vy = -p.vy * 0.8f; }
        } else {
            if (p.x >  1.0f) p.x -= 2.0f;
            if (p.x < -1.0f) p.x += 2.0f;
            if (p.y >  1.0f) p.y -= 2.0f;
            if (p.y < -1.0f) p.y += 2.0f;
        }
        ++i;
    }
}

void ParticleSystem::updateEcological(
    const common::ComputeBudget& budget,
    common::Behaviour behaviour,
    float arousal,
    float dt) noexcept
{
    trimToLimit(budget.max_particles);
    if (dt <= 0.0f || budget.max_particles == 0 ||
        behaviour == common::Behaviour::Dormant ||
        budget.render_mode == common::RenderMode::Stealth ||
        budget.render_mode == common::RenderMode::DormantFrozen) {
        if (budget.max_particles == 0) trimToLimit(0);
        return;
    }

    const float safeDt = std::min(dt, 0.25f);
    const float safeArousal = std::isfinite(arousal) ? std::clamp(arousal, 0.0f, 1.0f) : 0.2f;

    // 1. Determine target active count & spawn rate within budget
    float fillRatio = 0.35f;
    float emitRate  = 18.0f;
    uint8_t kind    = 0;
    switch (behaviour) {
        case common::Behaviour::Overdrive:  fillRatio = 0.95f; emitRate = 65.0f; kind = 2; break;
        case common::Behaviour::Exploring:  fillRatio = 0.70f; emitRate = 35.0f; kind = 0; break;
        case common::Behaviour::Foraging:   fillRatio = 0.55f; emitRate = 25.0f; kind = 1; break;
        case common::Behaviour::Stressed:   fillRatio = 0.50f; emitRate = 30.0f; kind = 3; break;
        case common::Behaviour::Observing:  fillRatio = 0.45f; emitRate = 20.0f; kind = 0; break;
        case common::Behaviour::Recovering: fillRatio = 0.30f; emitRate = 12.0f; kind = 1; break;
        default:                            fillRatio = 0.28f; emitRate = 10.0f; kind = 0; break;
    }

    const uint32_t targetCount = std::min(
        budget.max_particles,
        static_cast<uint32_t>(static_cast<float>(budget.max_particles) * fillRatio));

    emitAccum_ += emitRate * safeDt;
    while (emitAccum_ >= 1.0f && activeCount_ < targetCount) {
        emitAccum_ -= 1.0f;
        Particle* p = activate();
        if (!p) break;

        const float angle = nextDeterministicRand() * 6.2831853f;
        const float r = (behaviour == common::Behaviour::Foraging)
            ? (0.65f + 0.30f * nextDeterministicRand())
            : (0.20f + 0.45f * nextDeterministicRand());

        p->x    = std::cos(angle) * r;
        p->y    = std::sin(angle) * r;
        p->life = 0.65f + 0.35f * nextDeterministicRand();
        p->size = (behaviour == common::Behaviour::Overdrive)
            ? (0.55f + 0.45f * nextDeterministicRand())
            : (0.30f + 0.45f * nextDeterministicRand());
        p->kind = kind;

        const float speed = (behaviour == common::Behaviour::Overdrive)
            ? (0.55f + 0.65f * safeArousal)
            : (behaviour == common::Behaviour::Foraging ? 0.25f : 0.35f);
        if (behaviour == common::Behaviour::Foraging) {
            // Drift gently inward toward organism core
            p->vx = -std::cos(angle) * speed;
            p->vy = -std::sin(angle) * speed;
        } else if (behaviour == common::Behaviour::Overdrive) {
            // Tangential vortex + outward burst
            p->vx = (-std::sin(angle) * 0.8f + std::cos(angle) * 0.5f) * speed;
            p->vy = ( std::cos(angle) * 0.8f + std::sin(angle) * 0.5f) * speed;
        } else {
            p->vx = -std::sin(angle) * speed;
            p->vy =  std::cos(angle) * speed;
        }
    }
    emitAccum_ = std::min(emitAccum_, 4.0f);

    // 2. Steer & integrate particles
    const float decay = (behaviour == common::Behaviour::Overdrive) ? 0.65f : 0.32f;
    uint32_t i = 0;
    while (i < activeCount_) {
        Particle& p = pool_[i];
        p.life -= safeDt * decay;
        if (p.life <= 0.0f) {
            deactivate(i);
            continue;
        }

        if (budget.enable_complex_physics) {
            const float r2 = p.x * p.x + p.y * p.y + 0.02f;
            if (behaviour == common::Behaviour::Overdrive) {
                // Strong vortex swirl around core
                p.vx += (-p.y * 1.4f - p.x * 0.3f) * safeDt;
                p.vy += ( p.x * 1.4f - p.y * 0.3f) * safeDt;
            } else if (behaviour == common::Behaviour::Foraging) {
                // Weak central attraction
                p.vx += (-p.x / r2) * 0.08f * safeDt;
                p.vy += (-p.y / r2) * 0.08f * safeDt;
            } else if (behaviour == common::Behaviour::Recovering) {
                p.vy -= 0.25f * safeDt; // Soft rising embers
            } else if (behaviour == common::Behaviour::Stressed) {
                p.vx += (nextDeterministicRand() - 0.5f) * 2.2f * safeDt;
                p.vy += (nextDeterministicRand() - 0.5f) * 2.2f * safeDt;
            }
        }

        p.x += p.vx * safeDt;
        p.y += p.vy * safeDt;

        // Soft boundary clamp
        if (p.x >  1.0f) { p.x =  1.0f; p.vx = -std::abs(p.vx) * 0.7f; }
        if (p.x < -1.0f) { p.x = -1.0f; p.vx =  std::abs(p.vx) * 0.7f; }
        if (p.y >  1.0f) { p.y =  1.0f; p.vy = -std::abs(p.vy) * 0.7f; }
        if (p.y < -1.0f) { p.y = -1.0f; p.vy =  std::abs(p.vy) * 0.7f; }

        ++i;
    }
}

} // namespace prometheus::body
