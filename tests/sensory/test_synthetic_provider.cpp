#include "gtest/gtest.h"
#include "prometheus/sensory/SyntheticProvider.hpp"
#include "prometheus/sensory/SensorWorker.hpp"
#include <chrono>
#include <thread>

using prometheus::common::HostContext;
using prometheus::common::HostObservation;
using prometheus::sensory::SensorWorker;
using prometheus::sensory::SensoryProvider;
using prometheus::sensory::SyntheticProvider;

TEST(SyntheticProviderTest, GamingSurgeProvides3DGpuAndCadenceWithoutThrashing) {
    const auto frames = SyntheticProvider::buildCurve("gaming-surge");
    ASSERT_GE(frames.size(), 60u);

    const auto& active = frames[20];
    ASSERT_TRUE(active.gpu.has_value());
    EXPECT_GT(active.gpu->engine_3d_load, 0.60f);
    EXPECT_EQ(active.foreground_context, HostContext::HighIntensity3D);
    EXPECT_TRUE(active.page_fault_rate_norm.valid);
    EXPECT_LT(active.page_fault_rate_norm.value, 0.15f);
    EXPECT_FALSE(active.is_fullscreen_exclusive);
}

TEST(SyntheticProviderTest, GamingStealthSetsExclusiveFullscreenAndHighGpu) {
    const auto frames = SyntheticProvider::buildCurve("gaming-stealth");
    ASSERT_GE(frames.size(), 60u);

    const auto& inGame = frames[20];
    EXPECT_TRUE(inGame.is_fullscreen_exclusive);
    ASSERT_TRUE(inGame.gpu.has_value());
    EXPECT_GE(inGame.gpu->engine_3d_load, 0.85f);

    const auto& postGame = frames[55];
    EXPECT_FALSE(postGame.is_fullscreen_exclusive);
}

TEST(SyntheticProviderTest, MemoryLeakRampsCommitAndPageFaultThrashing) {
    const auto frames = SyntheticProvider::buildCurve("memory-leak");
    ASSERT_GE(frames.size(), 60u);
    EXPECT_GT(frames.back().ram_commit_ratio.value, 0.90f);
    EXPECT_GT(frames.back().page_fault_rate_norm.value, 0.85f);
}

TEST(SyntheticProviderTest, GpuMissingLeavesGpuOptionalNullopt) {
    const auto frames = SyntheticProvider::buildCurve("gpu-missing");
    ASSERT_FALSE(frames.empty());
    for (const auto& f : frames) {
        EXPECT_FALSE(f.gpu.has_value());
        EXPECT_TRUE(f.cpu_load.valid);
    }
}

TEST(SensorWorkerTest, StaleTimestampClearsAllTelemetryValidityFlags) {
    class FrozenOldProvider final : public SensoryProvider {
    public:
        HostObservation latest() const override {
            HostObservation o;
            o.timestamp            = std::chrono::steady_clock::now() - std::chrono::seconds(10);
            o.cpu_load             = {0.8f, true};
            o.ram_commit_ratio     = {0.7f, true};
            o.page_fault_rate_norm = {0.2f, true};
            o.self_cpu_pct         = {0.5f, true};
            o.self_private_ws_mb   = {40.0f, true};
            o.gpu                  = HostObservation::GpuInfo{0.7f, 0.1f, 0.5f};
            return o;
        }
    };

    SensorWorker worker(std::make_shared<FrozenOldProvider>(), 200, 1000);
    worker.start();
    const auto obs = worker.latest();
    worker.stop();

    EXPECT_FALSE(obs.cpu_load.valid);
    EXPECT_FALSE(obs.ram_commit_ratio.valid);
    EXPECT_FALSE(obs.page_fault_rate_norm.valid);
    EXPECT_FALSE(obs.self_cpu_pct.valid);
    EXPECT_FALSE(obs.self_private_ws_mb.valid);
    EXPECT_FALSE(obs.gpu.has_value());
}
