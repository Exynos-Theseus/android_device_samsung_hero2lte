// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: a stand-in for libbase's LOG()/PLOG(), only for run-host-test.sh (building the
// power HAL's logic without an Android tree).  The Soong test module uses the real libbase.

#pragma once

#include <cerrno>
#include <cstring>
#include <iostream>
#include <sstream>

namespace theseus_stub {
class LogLine {
  public:
    LogLine(const char* level, bool withErrno) : mErrno(withErrno ? errno : 0), mLevel(level) {}
    ~LogLine() {
        if (mErrno != 0) mStream << ": " << strerror(mErrno);
        std::cerr << mLevel << " " << mStream.str() << "\n";
    }
    std::ostream& stream() { return mStream; }

  private:
    int mErrno;
    const char* mLevel;
    std::ostringstream mStream;
};
}  // namespace theseus_stub

#define LOG(severity) ::theseus_stub::LogLine(#severity, false).stream()
#define PLOG(severity) ::theseus_stub::LogLine(#severity, true).stream()
