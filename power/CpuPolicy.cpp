// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: SM-G935F power HAL, one cpufreq policy in sysfs.
//
// What the kernel does with the value written (mainline 6.18, drivers/cpufreq/cpufreq.c):
// scaling_min_freq updates the policy's user FREQ_QOS_MIN request; cpufreq_set_policy() then
// reads the aggregated QoS minimum and maximum (the maximum includes the cpufreq cooling
// device's FREQ_QOS_MAX request, i.e. the TMU limit) and the driver's verify
// (cpufreq_generic_frequency_table_verify -> cpufreq_verify_within_limits) clamps the minimum
// to the maximum.  So a floor never lifts the frequency above the thermal limit, even if the
// limit drops after this file read scaling_max_freq; reading scaling_max_freq first only keeps
// the request itself within the limit.

#define LOG_TAG "power-hero2lte"

#include "CpuPolicy.h"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <android-base/logging.h>

#include "BoostPlan.h"

namespace theseus::power {
namespace {

bool readFile(const std::string& path, std::string* out) {
    std::ifstream in(path);
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    *out = ss.str();
    return true;
}

bool parseKhz(const std::string& text, uint32_t* out) {
    const char* begin = text.c_str();
    char* end = nullptr;
    errno = 0;
    unsigned long v = strtoul(begin, &end, 10);
    if (end == begin || errno != 0 || v == 0 || v > UINT32_MAX) return false;
    *out = static_cast<uint32_t>(v);
    return true;
}

}  // namespace

uint32_t CpuPolicy::readKhz(const char* attr) const {
    std::string text;
    uint32_t khz = 0;
    if (!readFile(mDir + "/" + attr, &text) || !parseKhz(text, &khz)) return 0;
    return khz;
}

bool CpuPolicy::probe() {
    if (mProbed) return true;
    const uint32_t min = readKhz("cpuinfo_min_freq");
    const uint32_t max = readKhz("cpuinfo_max_freq");
    std::string text;
    if (min == 0 || max < min || !readFile(mDir + "/scaling_available_frequencies", &text)) {
        return false;
    }
    std::vector<uint32_t> available;
    std::istringstream in(text);
    std::string word;
    while (in >> word) {
        uint32_t khz = 0;
        if (!parseKhz(word, &khz)) return false;
        // Only operating points within the policy's hardware limits (they all are; this only
        // guards against a misread table).
        if (khz >= min && khz <= max) available.push_back(khz);
    }
    if (available.empty()) return false;
    mCpuinfoMin = min;
    mCpuinfoMax = max;
    mAvailable = std::move(available);
    mProbed = true;
    LOG(INFO) << mName << ": " << mDir << ", " << mCpuinfoMin << "-" << mCpuinfoMax << " kHz, "
              << mAvailable.size() << " operating points";
    return true;
}

bool CpuPolicy::setFloor(uint32_t want) {
    if (!probe()) return false;
    uint32_t khz = mCpuinfoMin;
    if (want != 0) {
        const uint32_t max = readKhz("scaling_max_freq");
        if (max == 0) {
            LOG(ERROR) << mName << ": cannot read scaling_max_freq, no floor";
        } else {
            const uint32_t cap = std::min(max, mCpuinfoMax);
            const uint32_t floor = selectFloor(mAvailable, want, cap);
            if (floor != 0) khz = std::max(floor, mCpuinfoMin);
        }
    }
    if (khz == mWritten) return true;

    const std::string path = mDir + "/scaling_min_freq";
    const std::string value = std::to_string(khz);
    // No O_CREAT: if the policy disappeared, this must fail instead of trying to create a file.
    // O_TRUNC as a shell redirection does (no effect on sysfs; keeps the host test's plain files
    // exact).
    const int fd = open(path.c_str(), O_WRONLY | O_TRUNC | O_CLOEXEC);
    if (fd < 0) {
        PLOG(ERROR) << "open " << path;
        mWritten = kUnknown;
        return false;
    }
    const ssize_t n = write(fd, value.data(), value.size());
    const int err = errno;
    close(fd);
    if (n != static_cast<ssize_t>(value.size())) {
        errno = err;
        PLOG(ERROR) << "write " << value << " to " << path;
        mWritten = kUnknown;
        return false;
    }
    mWritten = khz;
    return true;
}

}  // namespace theseus::power
