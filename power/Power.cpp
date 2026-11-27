// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: Galaxy S7 edge (SM-G935F) power HAL (AIDL android.hardware.power V7, the
// version Android 17's framework compatibility matrix 202604 asks for: 5-7).
//
// The CPU governor is schedutil (mainline 6.18, exynos8890-cpufreq).  schedutil
// raises the frequency only after the load has shown up in the PELT averages, so the first
// frames of a scroll or of an app start run at the low operating points and are late.  This HAL
// raises the minimum frequency (scaling_min_freq) of both clusters for a short time instead:
//
//   Boost::INTERACTION    every touch (PowerManagerService sends it on user activity, with
//                         durationMs 0): floor A53 1170 MHz, Mongoose 1352 MHz for 200 ms after
//                         the last one
//   Mode::LAUNCH          while an app starts (at most 3 s): floor = the highest operating point
//                         (A53 1482, Mongoose 1872 MHz)
//   Mode::INTERACTIVE     off (display off) cancels the boosts
//   Mode::SUSTAINED_PERFORMANCE, Mode::LOW_POWER
//                         no boosts while on (consistent performance / battery saver); no cap
//
// A floor is never above the policy's current scaling_max_freq, which includes the TMU's limit,
// and the kernel clamps the minimum to the maximum anyway (CpuPolicy.cpp).  Only the existing
// operating points are written.  Nothing else is touched: no maximum, no voltage, no governor
// tunable, no cgroup.
//
// Hint sessions (ADPF), the session channel, CPU/GPU headroom and composition data are not
// supported: those methods return EX_UNSUPPORTED_OPERATION, which is what IPower.aidl asks for
// "if hint session is not supported".  getHintSessionPreferredRate failing makes the framework's
// HintManagerService see the rate -1 and report sessions as unsupported to apps
// (com_android_server_hint_HintManagerService.cpp, HintManagerService.isHintSessionSupported(),
// android17-release).
//
// Tuning without a rebuild (read on every hint, so a setprop takes effect at the next touch):
//   vendor.theseus.power.boost             false: no boosts at all (default true)
//   vendor.theseus.power.interaction_ms    INTERACTION duration (0-5000, default 200)
//   vendor.theseus.power.launch_ms         LAUNCH safety timeout (0-10000, default 3000)
//   vendor.theseus.power.interaction_{little,big}_khz, vendor.theseus.power.launch_{little,big}_khz
//                                          the floors (0 = none)

#define LOG_TAG "power-hero2lte"

#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include <aidl/android/hardware/power/BnPower.h>
#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <android/binder_enums.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include "Booster.h"
#include "CpuPolicy.h"

namespace aidl::android::hardware::power::impl::hero2lte {
namespace {

using ::theseus::power::Booster;
using ::theseus::power::Config;
using ::theseus::power::CpuPolicy;
using ::theseus::power::Ms;

// Order of the floors in Config::floors: little, big
constexpr char kLittlePolicy[] = "/sys/devices/system/cpu/cpufreq/policy0";  // cpu0-3, A53
constexpr char kBigPolicy[] = "/sys/devices/system/cpu/cpufreq/policy4";     // cpu4-7, Mongoose

// Operating points (kernel exynos8890-cpufreq, -mngs DTB): A53 442-1482 MHz, Mongoose
// 728-1872 MHz.  INTERACTION: about the middle of each range (the stock interactive governor's
// hispeed_freq was 858 / 1248 MHz, init.samsungexynos8890.rc of G935FXXU8EVG9; schedutil has no
// such jump, so the floor is one step higher).  LAUNCH: the top operating point.
constexpr uint32_t kInteractionLittleKhz = 1170000;
constexpr uint32_t kInteractionBigKhz = 1352000;
constexpr uint32_t kLaunchLittleKhz = 1482000;
constexpr uint32_t kLaunchBigKhz = 1872000;

Config readConfig() {
    using ::android::base::GetBoolProperty;
    using ::android::base::GetIntProperty;
    using ::android::base::GetUintProperty;
    Config config;
    config.enabled = GetBoolProperty("vendor.theseus.power.boost", true);
    config.interactionDefault =
            Ms(GetIntProperty<int32_t>("vendor.theseus.power.interaction_ms", 200, 0, 5000));
    config.launchTimeout =
            Ms(GetIntProperty<int32_t>("vendor.theseus.power.launch_ms", 3000, 0, 10000));
    auto khz = [](const char* key, uint32_t def) {
        return GetUintProperty<uint32_t>(key, def, 10000000);
    };
    config.floors.interaction = {
            khz("vendor.theseus.power.interaction_little_khz", kInteractionLittleKhz),
            khz("vendor.theseus.power.interaction_big_khz", kInteractionBigKhz),
    };
    config.floors.launch = {
            khz("vendor.theseus.power.launch_little_khz", kLaunchLittleKhz),
            khz("vendor.theseus.power.launch_big_khz", kLaunchBigKhz),
    };
    return config;
}

bool modeSupported(Mode type) {
    switch (type) {
        case Mode::INTERACTIVE:
        case Mode::LAUNCH:
        case Mode::SUSTAINED_PERFORMANCE:
        case Mode::LOW_POWER:
            return true;
        default:
            return false;
    }
}

bool boostSupported(Boost type) {
    return type == Boost::INTERACTION;
}

int64_t bit(int32_t value) {
    return (value >= 0 && value < 64) ? (int64_t{1} << value) : 0;
}

ndk::ScopedAStatus unsupported() {
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

std::vector<CpuPolicy> policies() {
    std::vector<CpuPolicy> list;
    list.emplace_back(kLittlePolicy, "policy0 (A53)");
    list.emplace_back(kBigPolicy, "policy4 (Mongoose)");
    return list;
}

class Power : public BnPower {
  public:
    Power() : mBooster(policies()) {}

    ndk::ScopedAStatus setMode(Mode type, bool enabled) override {
        switch (type) {
            case Mode::INTERACTIVE:
                mBooster.setInteractive(enabled);
                break;
            case Mode::LAUNCH:
                mBooster.launch(readConfig(), enabled);
                break;
            case Mode::SUSTAINED_PERFORMANCE:
                mBooster.setSustained(enabled);
                break;
            case Mode::LOW_POWER:
                mBooster.setLowPower(enabled);
                break;
            default:
                break;
        }
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus isModeSupported(Mode type, bool* supported) override {
        *supported = modeSupported(type);
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus setBoost(Boost type, int32_t durationMs) override {
        if (type == Boost::INTERACTION) mBooster.interaction(readConfig(), durationMs);
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus isBoostSupported(Boost type, bool* supported) override {
        *supported = boostSupported(type);
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus createHintSession(int32_t, int32_t, const std::vector<int32_t>&, int64_t,
                                         std::shared_ptr<IPowerHintSession>*) override {
        return unsupported();
    }

    ndk::ScopedAStatus getHintSessionPreferredRate(int64_t*) override { return unsupported(); }

    ndk::ScopedAStatus createHintSessionWithConfig(int32_t, int32_t, const std::vector<int32_t>&,
                                                   int64_t, SessionTag, SessionConfig*,
                                                   std::shared_ptr<IPowerHintSession>*) override {
        return unsupported();
    }

    ndk::ScopedAStatus getSessionChannel(int32_t, int32_t, ChannelConfig*) override {
        return unsupported();
    }

    ndk::ScopedAStatus closeSessionChannel(int32_t, int32_t) override {
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus getSupportInfo(SupportInfo* info) override {
        *info = SupportInfo{};
        info->usesSessions = false;
        for (Boost type : ndk::enum_range<Boost>()) {
            if (boostSupported(type)) info->boosts |= bit(static_cast<int32_t>(type));
        }
        for (Mode type : ndk::enum_range<Mode>()) {
            if (modeSupported(type)) info->modes |= bit(static_cast<int32_t>(type));
        }
        info->sessionHints = 0;
        info->sessionModes = 0;
        info->sessionTags = 0;
        // compositionData and headroom keep their defaults: not supported
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus getCpuHeadroom(const CpuHeadroomParams&, CpuHeadroomResult*) override {
        return unsupported();
    }

    ndk::ScopedAStatus getGpuHeadroom(const GpuHeadroomParams&, GpuHeadroomResult*) override {
        return unsupported();
    }

    ndk::ScopedAStatus sendCompositionData(const std::vector<CompositionData>&) override {
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus sendCompositionUpdate(const CompositionUpdate&) override {
        return ndk::ScopedAStatus::ok();
    }

    // dumpsys android.hardware.power.IPower/default
    binder_status_t dump(int fd, const char**, uint32_t) override {
        const Config config = readConfig();
        std::string out = "Exynos Theseus power HAL (hero2lte)\n" + mBooster.describe();
        out += "config: enabled " + std::to_string(config.enabled) + ", interaction " +
               std::to_string(config.interactionDefault.count()) + " ms (floors " +
               std::to_string(config.floors.interaction[0]) + " / " +
               std::to_string(config.floors.interaction[1]) + " kHz), launch timeout " +
               std::to_string(config.launchTimeout.count()) + " ms (floors " +
               std::to_string(config.floors.launch[0]) + " / " +
               std::to_string(config.floors.launch[1]) + " kHz)\n";
        for (const char* policy : {kLittlePolicy, kBigPolicy}) {
            std::string min, max, cur;
            const std::string dir(policy);
            ::android::base::ReadFileToString(dir + "/scaling_min_freq", &min);
            ::android::base::ReadFileToString(dir + "/scaling_max_freq", &max);
            ::android::base::ReadFileToString(dir + "/scaling_cur_freq", &cur);
            out += dir + ": scaling_min_freq " + ::android::base::Trim(min) +
                   ", scaling_max_freq " + ::android::base::Trim(max) + ", scaling_cur_freq " +
                   ::android::base::Trim(cur) + "\n";
        }
        ::android::base::WriteStringToFd(out, fd);
        return STATUS_OK;
    }

  private:
    Booster mBooster;
};

}  // namespace
}  // namespace aidl::android::hardware::power::impl::hero2lte

int main() {
    using aidl::android::hardware::power::impl::hero2lte::Power;
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto power = ndk::SharedRefBase::make<Power>();
    const std::string instance = std::string(Power::descriptor) + "/default";
    CHECK_EQ(AServiceManager_addService(power->asBinder().get(), instance.c_str()), STATUS_OK);
    LOG(INFO) << "registered " << instance;
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;  // not reached
}
