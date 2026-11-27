// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: SM-G935F power HAL, the boost timing and the floor selection.
//
// Pure logic, no Android or sysfs dependency, so that it builds and is tested on the host
// (power/test/boost_plan_test.cpp).  Power.cpp feeds it the framework's hints and applies the
// level it returns as a minimum frequency on each cpufreq policy.

#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

namespace theseus::power {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Ms = std::chrono::milliseconds;

// The boost in effect.  A higher level wins while both are active.
enum class Level {
    kNone = 0,
    kInteraction = 1,  // Boost::INTERACTION: a short floor after each touch
    kLaunch = 2,       // Mode::LAUNCH: a higher floor while an app starts
};

struct Plan {
    Level level = Level::kNone;
    // When the level returned here changes on its own (a boost expires); none = only a new hint
    // changes it.
    std::optional<TimePoint> nextChange;
};

// Boost::INTERACTION's durationMs: PowerManagerService sends 0 ("the HAL decides"), then the
// default; any other value is taken as given, up to max.
inline Ms resolveDuration(int32_t durationMs, Ms def, Ms max) {
    if (durationMs <= 0) return std::min(def, max);
    return std::min(Ms(durationMs), max);
}

class BoostState {
  public:
    // A touch (or any user activity) at now: the interaction boost lasts until now + duration,
    // or longer if an earlier one already lasts longer.  Ignored while the display is off.
    void interaction(TimePoint now, Ms duration) {
        if (!mInteractive || duration <= Ms(0)) return;
        const TimePoint end = now + duration;
        if (!mInteractionEnd || end > *mInteractionEnd) mInteractionEnd = end;
    }

    // Mode::LAUNCH on/off.  The framework turns it off when the launch is done; timeout is the
    // safety net in case the "off" never comes.
    void launch(TimePoint now, bool on, Ms timeout) {
        if (on && mInteractive && timeout > Ms(0)) {
            mLaunchEnd = now + timeout;
        } else {
            mLaunchEnd.reset();
        }
    }

    // Mode::INTERACTIVE: off (display off, device appears asleep) cancels every boost.
    void setInteractive(bool on) {
        mInteractive = on;
        if (!on) {
            mInteractionEnd.reset();
            mLaunchEnd.reset();
        }
    }

    // Mode::SUSTAINED_PERFORMANCE and Mode::LOW_POWER suppress the boosts while they are on
    // (sustained: no bursts, only what the governor and the thermal limits give; low power:
    // battery saver).  The hints that arrive meanwhile are still recorded, so a launch that is
    // still running when the mode ends gets its boost back.
    void setSustained(bool on) { mSustained = on; }
    void setLowPower(bool on) { mLowPower = on; }
    // vendor.theseus.power.boost=false: the same, for testing with and without boosts.
    void setEnabled(bool on) { mEnabled = on; }

    bool interactive() const { return mInteractive; }
    bool sustained() const { return mSustained; }
    bool lowPower() const { return mLowPower; }
    bool enabled() const { return mEnabled; }
    bool boostsAllowed() const { return mEnabled && mInteractive && !mSustained && !mLowPower; }

    Plan evaluate(TimePoint now) const {
        Plan plan;
        if (!boostsAllowed()) return plan;
        if (mLaunchEnd && now < *mLaunchEnd) {
            plan.level = Level::kLaunch;
            plan.nextChange = *mLaunchEnd;
            return plan;
        }
        if (mInteractionEnd && now < *mInteractionEnd) {
            plan.level = Level::kInteraction;
            plan.nextChange = *mInteractionEnd;
        }
        return plan;
    }

  private:
    bool mInteractive = true;  // PowerManagerService sets INTERACTIVE true when it starts
    bool mSustained = false;
    bool mLowPower = false;
    bool mEnabled = true;
    std::optional<TimePoint> mInteractionEnd;
    std::optional<TimePoint> mLaunchEnd;
};

// The scaling_min_freq to write for a wanted floor, all in kHz.
//   available  the policy's scaling_available_frequencies (any order)
//   want       the wanted floor; 0 = no floor
//   cap        the policy's current scaling_max_freq (this already includes the thermal limit:
//              the cpufreq core reports the aggregated QoS maximum there)
// Returns the lowest operating point >= want that is <= cap; if want is above cap, the highest
// operating point <= cap; 0 if no floor is wanted or no operating point is <= cap (then the
// caller writes cpuinfo_min_freq, the kernel default).  The result is therefore never above cap
// and always one of the policy's own operating points.
inline uint32_t selectFloor(std::vector<uint32_t> available, uint32_t want, uint32_t cap) {
    if (want == 0) return 0;
    std::sort(available.begin(), available.end());
    uint32_t best = 0;
    for (uint32_t khz : available) {
        if (khz > cap) break;
        best = khz;
        if (khz >= want) break;
    }
    return best;
}

}  // namespace theseus::power
