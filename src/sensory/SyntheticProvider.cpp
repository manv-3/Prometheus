#include "prometheus/sensory/SyntheticProvider.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace prometheus::sensory {

namespace {

using common::HostContext;
using common::HostObservation;
using Clock = std::chrono::steady_clock;

constexpr std::size_t kFrameCount  = 64;
constexpr unsigned    kNoisySeed   = 0x5EEDu;
constexpr unsigned    kDropoutSeed = 0xC0FFEEu;

float clamp01(float v) noexcept {
    return std::clamp(v, 0.0f, 1.0f);
}

Clock::time_point tsAt(const Clock::time_point base, std::size_t i) {
    return base + std::chrono::seconds(i);
}

HostObservation makeFrame(Clock::time_point timestamp,
                          float cpuLoad,
                          float ramCommit,
                          bool cpuValid = true,
                          bool ramValid = true) noexcept {
    HostObservation o;
    o.timestamp            = timestamp;
    o.cpu_load             = {cpuLoad, cpuValid};
    o.ram_commit_ratio     = {ramCommit, ramValid};
    o.page_fault_rate_norm = {0.02f, ramValid};
    o.self_cpu_pct         = {0.4f, true};
    o.self_private_ws_mb   = {38.0f, true};
    o.user_idle_seconds    = {0.5f, true};
    o.input_cadence        = {0.35f, true};
    o.is_user_active       = true;
    o.foreground_context   = HostContext::Productivity;
    return o;
}

std::vector<HostObservation> steadyLow() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        auto o = makeFrame(tsAt(base, i), 0.15f, 0.30f);
        o.foreground_context = HostContext::DesktopIdle;
        o.input_cadence = {0.15f, true};
        v.push_back(o);
    }
    return v;
}

std::vector<HostObservation> rampUp() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kFrameCount - 1);
        auto o = makeFrame(tsAt(base, i), 0.15f + t * 0.75f, 0.25f + t * 0.65f);
        o.page_fault_rate_norm = {t * 0.75f, true};
        v.push_back(o);
    }
    return v;
}

std::vector<HostObservation> spike() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    const std::size_t spikeIdx = kFrameCount / 2;
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        if (i == spikeIdx) {
            auto o = makeFrame(tsAt(base, i), 0.95f, 0.92f);
            o.page_fault_rate_norm = {0.85f, true};
            v.push_back(o);
        } else {
            v.push_back(makeFrame(tsAt(base, i), 0.18f, 0.30f));
        }
    }
    return v;
}

std::vector<HostObservation> plateauHigh() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const float cpu = (i < 8) ? 0.15f : 0.88f;
        const float mem = (i < 8) ? 0.30f : 0.86f;
        auto o = makeFrame(tsAt(base, i), cpu, mem);
        o.page_fault_rate_norm = {(i < 8) ? 0.02f : 0.70f, true};
        v.push_back(o);
    }
    return v;
}

std::vector<HostObservation> rampDown() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kFrameCount - 1);
        v.push_back(makeFrame(tsAt(base, i), 0.90f - t * 0.75f, 0.85f - t * 0.60f));
    }
    return v;
}

std::vector<HostObservation> noisyAroundThreshold() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    std::mt19937 rng(kNoisySeed);
    std::uniform_real_distribution<float> noise(-0.12f, 0.12f);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const float cpuBase = 0.50f + 0.18f * std::sin(static_cast<float>(i) * 0.40f);
        const float memBase = 0.50f + 0.10f * std::sin(static_cast<float>(i) * 0.30f);
        v.push_back(makeFrame(tsAt(base, i),
                              clamp01(cpuBase + noise(rng)),
                              clamp01(memBase + noise(rng))));
    }
    return v;
}

std::vector<HostObservation> stale() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    constexpr std::size_t kStaleAfter = 12;
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const bool valid = i < kStaleAfter;
        const float cpu = clamp01(0.20f + 0.40f * static_cast<float>(i) / static_cast<float>(kFrameCount));
        const float mem = clamp01(0.30f + 0.30f * static_cast<float>(i) / static_cast<float>(kFrameCount));
        v.push_back(makeFrame(tsAt(base, i), cpu, mem, valid, valid));
    }
    return v;
}

std::vector<HostObservation> dropout() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    std::mt19937 rng(kDropoutSeed);
    std::uniform_real_distribution<float> draw(0.0f, 1.0f);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const bool valid = draw(rng) >= 0.25f;
        const float cpu = clamp01(0.30f + 0.50f * static_cast<float>(i) / static_cast<float>(kFrameCount));
        const float mem = clamp01(0.35f + 0.40f * static_cast<float>(i) / static_cast<float>(kFrameCount));
        v.push_back(makeFrame(tsAt(base, i), cpu, mem, valid, valid));
    }
    return v;
}

// Ecological v2 curve: active windowed/desktop gaming with spare thermal & RAM headroom
std::vector<HostObservation> gamingSurge() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const bool activeGame = (i >= 4 && i < 50);
        auto o = makeFrame(tsAt(base, i),
                           activeGame ? 0.62f : 0.16f,
                           activeGame ? 0.54f : 0.30f);
        o.page_fault_rate_norm = {0.03f, true};
        o.gpu = HostObservation::GpuInfo{
            activeGame ? 0.72f : 0.08f,
            activeGame ? 0.15f : 0.02f,
            activeGame ? 0.55f : 0.20f
        };
        o.thermal = HostObservation::ThermalInfo{activeGame ? 0.72f : 0.92f, false};
        o.input_cadence = {activeGame ? 0.90f : 0.20f, true};
        o.is_user_active = true;
        o.foreground_context = activeGame ? HostContext::HighIntensity3D : HostContext::DesktopIdle;
        v.push_back(o);
    }
    return v;
}

// Ecological v2 curve: exclusive/saturated fullscreen gaming triggering Stealth -> post-game cooldown
std::vector<HostObservation> gamingStealth() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const bool inGame = (i >= 6 && i < 44);
        auto o = makeFrame(tsAt(base, i),
                           inGame ? 0.74f : 0.18f,
                           inGame ? 0.58f : 0.32f);
        o.gpu = HostObservation::GpuInfo{
            inGame ? 0.94f : 0.06f,
            inGame ? 0.20f : 0.02f,
            inGame ? 0.80f : 0.20f
        };
        o.is_fullscreen_exclusive = inGame;
        o.is_fullscreen_any       = inGame;
        o.input_cadence           = {inGame ? 0.92f : 0.15f, true};
        o.foreground_context      = inGame ? HostContext::HighIntensity3D : HostContext::DesktopIdle;
        v.push_back(o);
    }
    return v;
}

// Ecological v2 curve: RAM leak + page-fault thrashing (threat without gaming kinetics)
std::vector<HostObservation> memoryLeak() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kFrameCount - 1);
        auto o = makeFrame(tsAt(base, i), 0.35f + 0.30f * t, 0.45f + 0.52f * t);
        o.page_fault_rate_norm = {clamp01(0.10f + 0.88f * t), true};
        o.foreground_context   = HostContext::Productivity;
        o.input_cadence        = {0.20f, true};
        v.push_back(o);
    }
    return v;
}

// Ecological v2 curve: nocturnal user absence on cool calm machine
std::vector<HostObservation> nocturnalIdle() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        auto o = makeFrame(tsAt(base, i), 0.06f, 0.24f);
        o.user_idle_seconds  = {600.0f + static_cast<float>(i), true};
        o.input_cadence      = {0.0f, true};
        o.is_user_active     = false;
        o.foreground_context = HostContext::DesktopIdle;
        v.push_back(o);
    }
    return v;
}

std::vector<HostObservation> gpuMissing() {
    const auto base = Clock::now();
    std::vector<HostObservation> v;
    v.reserve(kFrameCount);
    for (std::size_t i = 0; i < kFrameCount; ++i) {
        auto o = makeFrame(tsAt(base, i), 0.25f, 0.35f);
        o.gpu = std::nullopt;
        v.push_back(o);
    }
    return v;
}

std::vector<HostObservation> dispatch(std::string_view name) {
    if (name == "steady-low")             return steadyLow();
    if (name == "ramp-up")                 return rampUp();
    if (name == "spike")                   return spike();
    if (name == "plateau-high")            return plateauHigh();
    if (name == "ramp-down")               return rampDown();
    if (name == "noisy-around-threshold")  return noisyAroundThreshold();
    if (name == "stale")                   return stale();
    if (name == "dropout")                 return dropout();
    if (name == "gaming-surge")            return gamingSurge();
    if (name == "gaming-stealth")          return gamingStealth();
    if (name == "memory-leak")             return memoryLeak();
    if (name == "nocturnal-idle")          return nocturnalIdle();
    if (name == "gpu-missing")             return gpuMissing();
    return steadyLow();
}

} // anonymous namespace

std::vector<common::HostObservation>
SyntheticProvider::buildCurve(std::string_view curveName) {
    return dispatch(curveName);
}

SyntheticProvider::SyntheticProvider(std::string curveName)
    : sequence_(buildCurve(curveName)) {}

common::HostObservation SyntheticProvider::latest() const {
    if (sequence_.empty()) {
        return common::HostObservation{};
    }
    return sequence_[index_ % sequence_.size()];
}

void SyntheticProvider::advance() noexcept {
    if (!sequence_.empty()) {
        index_ = (index_ + 1) % sequence_.size();
    }
}

} // namespace prometheus::sensory
