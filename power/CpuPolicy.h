// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: SM-G935F power HAL, one cpufreq policy in sysfs.
//
// The only file written is scaling_min_freq.  scaling_max_freq, cpuinfo_* and
// scaling_available_frequencies are only read.

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace theseus::power {

class CpuPolicy {
  public:
    // dir: /sys/devices/system/cpu/cpufreq/policyN; name: for the logs and the dump
    CpuPolicy(std::string dir, std::string name) : mDir(std::move(dir)), mName(std::move(name)) {}

    // Reads cpuinfo_min_freq, cpuinfo_max_freq and scaling_available_frequencies if that has not
    // worked yet.  False if the policy does not exist (cpufreq.off=1, or an A53-only boot with
    // maxcpus=4: no policy4) or cannot be read; then try again on the next call.
    bool probe();

    // Writes the floor for want kHz (selectFloor() against the scaling_max_freq read now), or
    // cpuinfo_min_freq for want == 0.  Only writes when the value differs from the last one
    // written.  False on an error (logged).
    bool setFloor(uint32_t want);

    // Forgets the last value written, so that the next setFloor() writes in any case
    // (used once at start, after a possible crash of an earlier instance mid-boost).
    void invalidate() { mWritten = kUnknown; }

    const std::string& name() const { return mName; }
    bool present() const { return mProbed; }
    uint32_t written() const { return mWritten; }
    uint32_t cpuinfoMin() const { return mCpuinfoMin; }
    uint32_t cpuinfoMax() const { return mCpuinfoMax; }
    // Reads a numeric attribute of the policy (kHz); 0 if it cannot be read.
    uint32_t readKhz(const char* attr) const;

  private:
    static constexpr uint32_t kUnknown = UINT32_MAX;

    std::string mDir;
    std::string mName;
    bool mProbed = false;
    uint32_t mCpuinfoMin = 0;
    uint32_t mCpuinfoMax = 0;
    std::vector<uint32_t> mAvailable;
    uint32_t mWritten = kUnknown;
};

}  // namespace theseus::power
