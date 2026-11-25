// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: Galaxy S7 edge (SM-G935F) lights HAL (AIDL android.hardware.light V2).
//
//   BUTTONS        the Back/Recents touch key LEDs (abov-mc96ft16xx, on/off only)
//   NOTIFICATIONS, the MAX77854 RGB status LED (LED class multicolor: multi_intensity is
//   BATTERY,       "red green blue", brightness 0..max_brightness).  One LED for three
//   ATTENTION      requests: the highest one that is on wins (attention, notifications,
//                  battery).  Flashing is not done: a flashing request shows steady.
//   BACKLIGHT      the first entry in /sys/class/backlight, only if the panel driver
//                  registers one (the S6E3HF4 driver has no brightness control yet)
//
// Write access to the sysfs files is granted to the system user by ueventd.hero2lte.rc.

#include <dirent.h>
#include <unistd.h>

#include <array>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <aidl/android/hardware/light/BnLights.h>
#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

using aidl::android::hardware::light::BnLights;
using aidl::android::hardware::light::HwLight;
using aidl::android::hardware::light::HwLightState;
using aidl::android::hardware::light::LightType;

namespace {

constexpr char kButtonsDir[] = "/sys/class/leds/abov-touchkey::kbd_backlight";
constexpr char kRgbDir[] = "/sys/class/leds/rgb:status";
constexpr int32_t kBacklightId = static_cast<int32_t>(LightType::BACKLIGHT);
constexpr int32_t kButtonsId = static_cast<int32_t>(LightType::BUTTONS);
constexpr int32_t kBatteryId = static_cast<int32_t>(LightType::BATTERY);
constexpr int32_t kNotificationsId = static_cast<int32_t>(LightType::NOTIFICATIONS);
constexpr int32_t kAttentionId = static_cast<int32_t>(LightType::ATTENTION);

int ReadInt(const std::string& path, int fallback) {
    std::string value;
    if (!android::base::ReadFileToString(path, &value)) return fallback;
    int parsed = fallback;
    return android::base::ParseInt(android::base::Trim(value), &parsed) ? parsed : fallback;
}

bool WriteString(const std::string& path, const std::string& value) {
    if (android::base::WriteStringToFile(value, path)) return true;
    PLOG(ERROR) << "cannot write " << path;
    return false;
}

std::string FindBacklightDir() {
    std::unique_ptr<DIR, decltype(&closedir)> dir(opendir("/sys/class/backlight"), closedir);
    if (!dir) return "";
    while (struct dirent* entry = readdir(dir.get())) {
        if (entry->d_name[0] == '.') continue;
        return std::string("/sys/class/backlight/") + entry->d_name;
    }
    return "";
}

// ARGB color to 0..255, the usual luminance weights of AOSP lights HALs
int ColorToBrightness(int32_t color) {
    const int r = (color >> 16) & 0xff, g = (color >> 8) & 0xff, b = color & 0xff;
    return (77 * r + 150 * g + 29 * b) >> 8;
}

class Lights : public BnLights {
  public:
    Lights() : backlight_dir_(FindBacklightDir()) {
        if (!backlight_dir_.empty()) {
            backlight_max_ = ReadInt(backlight_dir_ + "/max_brightness", 0);
        }
        has_buttons_ = access((std::string(kButtonsDir) + "/brightness").c_str(), F_OK) == 0;
        rgb_max_ = ReadInt(std::string(kRgbDir) + "/max_brightness", 0);
        LOG(INFO) << "backlight " << (backlight_dir_.empty() ? "(none)" : backlight_dir_)
                  << " max " << backlight_max_ << ", buttons " << (has_buttons_ ? "yes" : "no")
                  << ", rgb max " << rgb_max_;
    }

    ndk::ScopedAStatus setLightState(int32_t id, const HwLightState& state) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (id == kBacklightId && backlight_max_ > 0) {
            // Scale to the panel's range; keep any non-zero request visible
            const int level = ColorToBrightness(state.color);
            int value = (level * backlight_max_ + 127) / 255;
            if (level > 0 && value == 0) value = 1;
            WriteString(backlight_dir_ + "/brightness", std::to_string(value));
            return ndk::ScopedAStatus::ok();
        }
        if (id == kButtonsId && has_buttons_) {
            WriteString(std::string(kButtonsDir) + "/brightness",
                        ColorToBrightness(state.color) > 0 ? "1" : "0");
            return ndk::ScopedAStatus::ok();
        }
        const int slot = RgbSlot(id);
        if (slot >= 0 && rgb_max_ > 0) {
            rgb_color_[slot] = state.color & 0xffffff;
            UpdateRgb();
            return ndk::ScopedAStatus::ok();
        }
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }

    ndk::ScopedAStatus getLights(std::vector<HwLight>* lights) override {
        if (backlight_max_ > 0) {
            lights->push_back({.id = kBacklightId, .ordinal = 0, .type = LightType::BACKLIGHT});
        }
        if (has_buttons_) {
            lights->push_back({.id = kButtonsId, .ordinal = 0, .type = LightType::BUTTONS});
        }
        if (rgb_max_ > 0) {
            lights->push_back({.id = kBatteryId, .ordinal = 0, .type = LightType::BATTERY});
            lights->push_back(
                    {.id = kNotificationsId, .ordinal = 0, .type = LightType::NOTIFICATIONS});
            lights->push_back({.id = kAttentionId, .ordinal = 0, .type = LightType::ATTENTION});
        }
        return ndk::ScopedAStatus::ok();
    }

  private:
    // Index into rgb_color_, highest priority first
    static int RgbSlot(int32_t id) {
        if (id == kAttentionId) return 0;
        if (id == kNotificationsId) return 1;
        if (id == kBatteryId) return 2;
        return -1;
    }

    void UpdateRgb() {
        int32_t color = 0;
        for (int32_t c : rgb_color_) {
            if (c != 0) {
                color = c;
                break;
            }
        }
        const int r = (color >> 16) & 0xff, g = (color >> 8) & 0xff, b = color & 0xff;
        // multi_intensity carries the colour; brightness scales it (0 = off)
        WriteString(std::string(kRgbDir) + "/multi_intensity",
                    std::to_string(r) + " " + std::to_string(g) + " " + std::to_string(b));
        WriteString(std::string(kRgbDir) + "/brightness", color != 0 ? std::to_string(rgb_max_) : "0");
    }

    std::mutex mutex_;
    std::string backlight_dir_;
    int backlight_max_ = 0;
    bool has_buttons_ = false;
    int rgb_max_ = 0;
    std::array<int32_t, 3> rgb_color_{};
};

}  // namespace

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto lights = ndk::SharedRefBase::make<Lights>();
    const std::string instance = std::string(Lights::descriptor) + "/default";
    CHECK_EQ(AServiceManager_addService(lights->asBinder().get(), instance.c_str()), STATUS_OK);
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;  // not reached
}
