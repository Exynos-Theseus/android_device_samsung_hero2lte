// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: SM-G935F power HAL, the thread that applies the boosts (Booster.h).

#define LOG_TAG "power-hero2lte"

#include "Booster.h"

#include <sstream>
#include <utility>

#include <android-base/logging.h>

namespace theseus::power {
namespace {

const char* levelName(Level level) {
    switch (level) {
        case Level::kNone:
            return "none";
        case Level::kInteraction:
            return "interaction";
        case Level::kLaunch:
            return "launch";
    }
    return "?";
}

uint32_t floorFor(Level level, const Floors& floors, size_t i) {
    const std::vector<uint32_t>* list = nullptr;
    if (level == Level::kInteraction) list = &floors.interaction;
    if (level == Level::kLaunch) list = &floors.launch;
    if (list == nullptr || i >= list->size()) return 0;
    return (*list)[i];
}

}  // namespace

Booster::Booster(std::vector<CpuPolicy> policies) : mPolicies(std::move(policies)) {
    // An earlier instance may have died in the middle of a boost: start from the kernel default.
    for (CpuPolicy& policy : mPolicies) {
        policy.invalidate();
        policy.setFloor(0);
    }
    mThread = std::thread(&Booster::run, this);
}

Booster::~Booster() {
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mStop = true;
    }
    mWake.notify_all();
    mThread.join();
    for (CpuPolicy& policy : mPolicies) policy.setFloor(0);
}

void Booster::update(const Config* config) {
    if (config != nullptr) {
        mState.setEnabled(config->enabled);
        mFloors = config->floors;
    }
    ++mGeneration;
    mWake.notify_all();
}

void Booster::interaction(const Config& config, int32_t durationMs) {
    std::lock_guard<std::mutex> lock(mMutex);
    ++mInteractions;
    mState.interaction(Clock::now(),
                       resolveDuration(durationMs, config.interactionDefault, config.interactionMax));
    update(&config);
}

void Booster::launch(const Config& config, bool on) {
    std::lock_guard<std::mutex> lock(mMutex);
    if (on) ++mLaunches;
    mState.launch(Clock::now(), on, config.launchTimeout);
    update(&config);
}

void Booster::setInteractive(bool on) {
    std::lock_guard<std::mutex> lock(mMutex);
    mState.setInteractive(on);
    update(nullptr);
}

void Booster::setSustained(bool on) {
    std::lock_guard<std::mutex> lock(mMutex);
    mState.setSustained(on);
    update(nullptr);
}

void Booster::setLowPower(bool on) {
    std::lock_guard<std::mutex> lock(mMutex);
    mState.setLowPower(on);
    update(nullptr);
}

void Booster::waitIdle() {
    std::unique_lock<std::mutex> lock(mMutex);
    mIdle.wait(lock, [this] { return mApplied == mGeneration; });
}

void Booster::apply(Level level, const Floors& floors) {
    for (size_t i = 0; i < mPolicies.size(); ++i) mPolicies[i].setFloor(floorFor(level, floors, i));
}

void Booster::run() {
    std::unique_lock<std::mutex> lock(mMutex);
    while (!mStop) {
        const uint64_t generation = mGeneration;
        const Plan plan = mState.evaluate(Clock::now());
        const Floors floors = mFloors;
        lock.unlock();

        apply(plan.level, floors);
        std::ostringstream status;
        for (const CpuPolicy& policy : mPolicies) {
            status << "  " << policy.name() << ": ";
            if (policy.present()) {
                status << "floor written " << policy.written() << " kHz (cpuinfo "
                       << policy.cpuinfoMin() << "-" << policy.cpuinfoMax() << ")\n";
            } else {
                status << "not present\n";
            }
        }

        lock.lock();
        if (plan.level != mLevel) {
            LOG(DEBUG) << "boost " << levelName(mLevel) << " -> " << levelName(plan.level);
            mLevel = plan.level;
        }
        mPolicyStatus = status.str();
        if (generation != mGeneration) continue;  // a new hint came in meanwhile
        mApplied = generation;
        mIdle.notify_all();
        const auto woken = [this, generation] { return mStop || mGeneration != generation; };
        if (plan.nextChange) {
            mWake.wait_until(lock, *plan.nextChange, woken);
        } else {
            mWake.wait(lock, woken);
        }
    }
}

std::string Booster::describe() {
    std::lock_guard<std::mutex> lock(mMutex);
    std::ostringstream out;
    out << "level: " << levelName(mLevel) << "\n"
        << "interactive: " << mState.interactive() << ", sustained: " << mState.sustained()
        << ", low power: " << mState.lowPower() << ", enabled: " << mState.enabled() << "\n"
        << "INTERACTION hints: " << mInteractions << ", LAUNCH starts: " << mLaunches << "\n"
        << "policies:\n"
        << mPolicyStatus;
    return out.str();
}

}  // namespace theseus::power
