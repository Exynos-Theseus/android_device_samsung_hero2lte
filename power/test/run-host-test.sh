#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: builds and runs the power HAL's host test without an Android tree (any C++17
# compiler; the logging stub in stub/ replaces libbase).  Output goes to a temporary directory.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O1 -pthread \
    -I"$here/stub" -I"$here/.." \
    "$here/../Booster.cpp" "$here/../CpuPolicy.cpp" "$here/boost_plan_test.cpp" \
    -o "$out/boost_plan_test"
"$out/boost_plan_test" "$out/sysfs"
