// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: SM-G935F power HAL, the thread that applies the boosts.
//
// The binder calls only record the hint and wake this thread (the AIDL setBoost/setMode are
// oneway, they must not wait for sysfs).  The thread evaluates BoostState and writes the floor
// of the current level to every policy, then sleeps until the level expires or a new hint comes.

#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "BoostPlan.h"
#include "CpuPolicy.h"

namespace theseus::power {

// Floors in kHz per policy, in the order of the policies given to Booster; 0 = no floor.
struct Floors {
    std::vector<uint32_t> interaction;
    std::vector<uint32_t> launch;
};

struct Config {
    bool enabled = true;
    Ms interactionDefault{200};  // Boost::INTERACTION with durationMs 0
    Ms interactionMax{5000};     // any longer durationMs is cut to this
    Ms launchTimeout{3000};      // Mode::LAUNCH without its "off"
    Floors floors;
};

class Booster {
  public:
    // Writes cpuinfo_min_freq to every policy that exists (no floor) and starts the thread.
    explicit Booster(std::vector<CpuPolicy> policies);
    ~Booster();

    Booster(const Booster&) = delete;
    Booster& operator=(const Booster&) = delete;

    void interaction(const Config& config, int32_t durationMs);
    void launch(const Config& config, bool on);
    void setInteractive(bool on);
    void setSustained(bool on);
    void setLowPower(bool on);

    // For the dump: one line per item.
    std::string describe();

    // Test hook: blocks until the thread has applied every hint recorded so far.
    void waitIdle();

  private:
    void update(const Config* config);
    void run();
    void apply(Level level, const Floors& floors);

    std::mutex mMutex;
    std::condition_variable mWake;
    std::condition_variable mIdle;
    BoostState mState;
    Floors mFloors;        // of the last Config seen
    uint64_t mGeneration = 0;  // bumped on every hint
    uint64_t mApplied = 0;     // generation the thread has applied
    bool mStop = false;
    // Statistics for the dump
    uint64_t mInteractions = 0;
    uint64_t mLaunches = 0;
    Level mLevel = Level::kNone;
    std::string mPolicyStatus;  // written by the thread after each apply

    std::vector<CpuPolicy> mPolicies;  // only the thread touches these after construction
    std::thread mThread;
};

}  // namespace theseus::power
