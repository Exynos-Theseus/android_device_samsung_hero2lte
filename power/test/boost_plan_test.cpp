// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
//
// Exynos Theseus: host test of the power HAL's logic (BoostPlan.h, CpuPolicy, Booster).
//
// No Android dependency besides LOG(): builds in the tree (cc_test_host power-hero2lte-host-test)
// or alone (test/run-host-test.sh).  The sysfs part runs against fake policy directories with
// the files the HAL reads and writes, laid out as on the phone (A53 442-1482 MHz, 11 operating
// points; Mongoose 728-1872 MHz, 12).  Argument: an empty directory to put them in (default: a
// new one under $TMPDIR or /tmp).

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "BoostPlan.h"
#include "Booster.h"
#include "CpuPolicy.h"

using namespace theseus::power;

namespace {

int gFailures = 0;
int gChecks = 0;

#define EXPECT(cond)                                                          \
    do {                                                                      \
        ++gChecks;                                                            \
        if (!(cond)) {                                                        \
            ++gFailures;                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                     \
    } while (0)

const std::vector<uint32_t> kLittle = {442000,  546000,  650000,  754000,  858000, 962000,
                                       1066000, 1170000, 1274000, 1378000, 1482000};
const std::vector<uint32_t> kBig = {728000,  832000,  936000,  1040000, 1144000, 1248000,
                                    1352000, 1456000, 1560000, 1664000, 1768000, 1872000};

void testResolveDuration() {
    EXPECT(resolveDuration(0, Ms(200), Ms(5000)) == Ms(200));
    EXPECT(resolveDuration(-5, Ms(200), Ms(5000)) == Ms(200));
    EXPECT(resolveDuration(50, Ms(200), Ms(5000)) == Ms(50));
    EXPECT(resolveDuration(99999, Ms(200), Ms(5000)) == Ms(5000));
    EXPECT(resolveDuration(0, Ms(9000), Ms(5000)) == Ms(5000));
}

void testInteraction() {
    const TimePoint t0{};
    BoostState s;
    EXPECT(s.evaluate(t0).level == Level::kNone);
    EXPECT(!s.evaluate(t0).nextChange);

    s.interaction(t0, Ms(200));
    Plan p = s.evaluate(t0);
    EXPECT(p.level == Level::kInteraction);
    EXPECT(p.nextChange && *p.nextChange == t0 + Ms(200));
    EXPECT(s.evaluate(t0 + Ms(199)).level == Level::kInteraction);
    EXPECT(s.evaluate(t0 + Ms(200)).level == Level::kNone);

    // A touch every 100 ms keeps it going; it ends 200 ms after the last one
    s.interaction(t0 + Ms(100), Ms(200));
    s.interaction(t0 + Ms(200), Ms(200));
    EXPECT(s.evaluate(t0 + Ms(399)).level == Level::kInteraction);
    EXPECT(s.evaluate(t0 + Ms(400)).level == Level::kNone);

    // A shorter later boost does not cut a longer earlier one
    BoostState s2;
    s2.interaction(t0, Ms(1000));
    s2.interaction(t0 + Ms(10), Ms(50));
    EXPECT(*s2.evaluate(t0 + Ms(20)).nextChange == t0 + Ms(1000));

    // Zero duration: nothing
    BoostState s3;
    s3.interaction(t0, Ms(0));
    EXPECT(s3.evaluate(t0).level == Level::kNone);
}

void testLaunch() {
    const TimePoint t0{};
    BoostState s;
    s.interaction(t0, Ms(200));
    s.launch(t0 + Ms(50), true, Ms(3000));
    Plan p = s.evaluate(t0 + Ms(60));
    EXPECT(p.level == Level::kLaunch);
    EXPECT(p.nextChange && *p.nextChange == t0 + Ms(3050));
    // Launch done while the touch boost still runs: back to the touch boost
    s.launch(t0 + Ms(100), false, Ms(3000));
    EXPECT(s.evaluate(t0 + Ms(100)).level == Level::kInteraction);
    EXPECT(s.evaluate(t0 + Ms(200)).level == Level::kNone);
    // No "off": the timeout ends it
    s.launch(t0 + Ms(1000), true, Ms(3000));
    EXPECT(s.evaluate(t0 + Ms(3999)).level == Level::kLaunch);
    EXPECT(s.evaluate(t0 + Ms(4000)).level == Level::kNone);
}

void testModes() {
    const TimePoint t0{};
    // Display off cancels and ignores
    BoostState s;
    s.interaction(t0, Ms(200));
    s.launch(t0, true, Ms(3000));
    s.setInteractive(false);
    EXPECT(s.evaluate(t0).level == Level::kNone);
    s.interaction(t0 + Ms(10), Ms(200));
    s.launch(t0 + Ms(10), true, Ms(3000));
    EXPECT(s.evaluate(t0 + Ms(20)).level == Level::kNone);
    s.setInteractive(true);
    EXPECT(s.evaluate(t0 + Ms(30)).level == Level::kNone);  // nothing left over
    s.interaction(t0 + Ms(40), Ms(200));
    EXPECT(s.evaluate(t0 + Ms(50)).level == Level::kInteraction);

    // Sustained performance, low power, disabled: suppressed, and back afterwards
    for (int which = 0; which < 3; ++which) {
        BoostState m;
        auto set = [&](bool on) {
            if (which == 0) m.setSustained(on);
            if (which == 1) m.setLowPower(on);
            if (which == 2) m.setEnabled(!on);
        };
        set(true);
        m.launch(t0, true, Ms(3000));
        m.interaction(t0, Ms(200));
        Plan p = m.evaluate(t0 + Ms(10));
        EXPECT(p.level == Level::kNone);
        EXPECT(!p.nextChange);
        set(false);
        EXPECT(m.evaluate(t0 + Ms(10)).level == Level::kLaunch);
    }
}

void testSelectFloor() {
    EXPECT(selectFloor(kLittle, 1170000, 1482000) == 1170000);
    EXPECT(selectFloor(kLittle, 1200000, 1482000) == 1274000);  // next operating point up
    EXPECT(selectFloor(kLittle, 1, 1482000) == 442000);
    EXPECT(selectFloor(kLittle, 0, 1482000) == 0);               // no floor
    EXPECT(selectFloor(kBig, 1352000, 1872000) == 1352000);
    EXPECT(selectFloor(kBig, 9999999, 1872000) == 1872000);      // never above the top
    // Thermal limit below the wanted floor: the limit, never above it
    EXPECT(selectFloor(kBig, 1352000, 1352000) == 1352000);
    EXPECT(selectFloor(kBig, 1872000, 1352000) == 1352000);
    EXPECT(selectFloor(kBig, 1352000, 728000) == 728000);
    EXPECT(selectFloor(kBig, 1352000, 1300000) == 1248000);      // limit between two points
    EXPECT(selectFloor(kLittle, 1482000, 1066000) == 1066000);
    EXPECT(selectFloor(kBig, 1352000, 700000) == 0);             // nothing <= limit
    // Order of the table does not matter
    std::vector<uint32_t> reversed(kBig.rbegin(), kBig.rend());
    EXPECT(selectFloor(reversed, 1300000, 1872000) == 1352000);
    // Exhaustive: result is an operating point, <= cap, and >= want when possible
    for (uint32_t cap : kBig) {
        for (uint32_t want = 600000; want <= 2000000; want += 26000) {
            const uint32_t f = selectFloor(kBig, want, cap);
            bool isPoint = false;
            for (uint32_t k : kBig) isPoint |= (k == f);
            EXPECT(isPoint);
            EXPECT(f <= cap);
            if (want <= cap) EXPECT(f >= want);
            if (want > cap) EXPECT(f == cap);
        }
    }
}

// ---------------------------------------------------------------- fake sysfs

void writeFile(const std::string& path, const std::string& text) {
    std::ofstream(path) << text;
}

std::string readFile(const std::string& path) {
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string makePolicy(const std::string& root, const char* name,
                       const std::vector<uint32_t>& table) {
    const std::string dir = root + "/" + name;
    mkdir(dir.c_str(), 0755);
    std::string avail;
    for (uint32_t k : table) avail += std::to_string(k) + " ";
    writeFile(dir + "/cpuinfo_min_freq", std::to_string(table.front()) + "\n");
    writeFile(dir + "/cpuinfo_max_freq", std::to_string(table.back()) + "\n");
    writeFile(dir + "/scaling_available_frequencies", avail + "\n");
    writeFile(dir + "/scaling_max_freq", std::to_string(table.back()) + "\n");
    writeFile(dir + "/scaling_min_freq", std::to_string(table.front()) + "\n");
    return dir;
}

void testCpuPolicy(const std::string& root) {
    const std::string dir = makePolicy(root, "cp-big", kBig);
    CpuPolicy p(dir, "big");
    EXPECT(p.probe());
    EXPECT(p.cpuinfoMin() == 728000 && p.cpuinfoMax() == 1872000);

    EXPECT(p.setFloor(1352000));
    EXPECT(readFile(dir + "/scaling_min_freq") == "1352000");
    // Thermal limit at 1040 MHz (the kernel reports it in scaling_max_freq): floor = the limit
    writeFile(dir + "/scaling_max_freq", "1040000\n");
    EXPECT(p.setFloor(1352000));
    EXPECT(readFile(dir + "/scaling_min_freq") == "1040000");
    EXPECT(p.setFloor(1872000));
    EXPECT(readFile(dir + "/scaling_min_freq") == "1040000");
    // No floor: the kernel default
    EXPECT(p.setFloor(0));
    EXPECT(readFile(dir + "/scaling_min_freq") == "728000");
    // Unreadable maximum: no floor instead of a guess
    unlink((dir + "/scaling_max_freq").c_str());
    EXPECT(p.setFloor(1352000));
    EXPECT(readFile(dir + "/scaling_min_freq") == "728000");
    // Unchanged value: no write (the file is changed behind its back and stays so)
    writeFile(dir + "/scaling_max_freq", "1872000\n");
    EXPECT(p.setFloor(1352000));
    writeFile(dir + "/scaling_min_freq", "sentinel");
    EXPECT(p.setFloor(1352000));
    EXPECT(readFile(dir + "/scaling_min_freq") == "sentinel");
    p.invalidate();
    EXPECT(p.setFloor(1352000));
    EXPECT(readFile(dir + "/scaling_min_freq") == "1352000");

    // A policy that does not exist (A53-only boot: no policy4): fails, creates nothing
    CpuPolicy missing(root + "/cp-none", "none");
    EXPECT(!missing.probe());
    EXPECT(!missing.setFloor(1352000));
    EXPECT(!exists(root + "/cp-none"));
    // ... and is picked up once it appears
    makePolicy(root, "cp-none", kBig);
    EXPECT(missing.setFloor(1352000));
    EXPECT(readFile(root + "/cp-none/scaling_min_freq") == "1352000");

    // A table with nonsense in it is refused
    const std::string bad = makePolicy(root, "cp-bad", kBig);
    writeFile(bad + "/scaling_available_frequencies", "728000 garbage\n");
    CpuPolicy badPolicy(bad, "bad");
    EXPECT(!badPolicy.probe());
}

bool waitFor(const std::string& path, const std::string& value, int timeoutMs) {
    for (int i = 0; i < timeoutMs; ++i) {
        if (readFile(path) == value) return true;
        std::this_thread::sleep_for(Ms(1));
    }
    return false;
}

void testBooster(const std::string& root) {
    const std::string little = makePolicy(root, "b-policy0", kLittle);
    const std::string big = makePolicy(root, "b-policy4", kBig);
    // Start from a floor left over by a crashed instance
    writeFile(big + "/scaling_min_freq", "1872000");

    Config config;
    config.interactionDefault = Ms(100);
    config.launchTimeout = Ms(300);
    config.floors.interaction = {1170000, 1352000};
    config.floors.launch = {1482000, 1872000};

    std::vector<CpuPolicy> policies;
    policies.emplace_back(little, "policy0");
    policies.emplace_back(big, "policy4");
    policies.emplace_back(root + "/b-absent", "absent");
    Booster b(std::move(policies));
    EXPECT(readFile(big + "/scaling_min_freq") == "728000");  // reset at start
    EXPECT(readFile(little + "/scaling_min_freq") == "442000");

    b.interaction(config, 0);
    b.waitIdle();
    EXPECT(readFile(little + "/scaling_min_freq") == "1170000");
    EXPECT(readFile(big + "/scaling_min_freq") == "1352000");
    EXPECT(waitFor(big + "/scaling_min_freq", "728000", 1000));  // expires after 100 ms
    EXPECT(readFile(little + "/scaling_min_freq") == "442000");

    b.launch(config, true);
    b.waitIdle();
    EXPECT(readFile(little + "/scaling_min_freq") == "1482000");
    EXPECT(readFile(big + "/scaling_min_freq") == "1872000");
    b.launch(config, false);
    b.waitIdle();
    EXPECT(readFile(big + "/scaling_min_freq") == "728000");

    // Launch without "off": the 300 ms timeout
    b.launch(config, true);
    b.waitIdle();
    EXPECT(readFile(big + "/scaling_min_freq") == "1872000");
    EXPECT(waitFor(big + "/scaling_min_freq", "728000", 2000));

    // Thermal limit: never above scaling_max_freq
    writeFile(big + "/scaling_max_freq", "1352000\n");
    b.launch(config, true);
    b.waitIdle();
    EXPECT(readFile(big + "/scaling_min_freq") == "1352000");
    b.launch(config, false);
    b.waitIdle();
    writeFile(big + "/scaling_max_freq", "1872000\n");

    // Display off cancels at once
    b.interaction(config, 5000);
    b.waitIdle();
    EXPECT(readFile(big + "/scaling_min_freq") == "1352000");
    b.setInteractive(false);
    b.waitIdle();
    EXPECT(readFile(big + "/scaling_min_freq") == "728000");
    b.setInteractive(true);

    // Sustained performance: no boost
    b.setSustained(true);
    b.interaction(config, 0);
    b.waitIdle();
    EXPECT(readFile(big + "/scaling_min_freq") == "728000");
    b.setSustained(false);
    b.waitIdle();
    EXPECT(exists(root + "/b-absent") == false);

    const std::string d = b.describe();
    EXPECT(d.find("not present") != std::string::npos);
}

}  // namespace

int main(int argc, char** argv) {
    std::string root;
    if (argc > 1) {
        root = argv[1];
        mkdir(root.c_str(), 0755);
    } else {
        const char* tmp = getenv("TMPDIR");
        std::string tmpl = std::string(tmp ? tmp : "/tmp") + "/power-hero2lte-test.XXXXXX";
        if (mkdtemp(tmpl.data()) == nullptr) {
            perror("mkdtemp");
            return 2;
        }
        root = tmpl;
    }

    testResolveDuration();
    testInteraction();
    testLaunch();
    testModes();
    testSelectFloor();
    testCpuPolicy(root);
    testBooster(root);

    printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
