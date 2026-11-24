#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: copy the Galaxy S7 edge's proprietary files into vendor/samsung/hero2lte/proprietary/.
#
# usage: device/samsung/hero2lte/extract-files.sh <extraction output dir> [vendor tree]
#   <extraction output dir>: the Wi-Fi/Bluetooth files extracted from the user's own stock
#   firmware, with the paths listed in proprietary-files.txt.
#   [vendor tree]: default <AOSP top>/vendor/samsung/hero2lte (also works on a plain checkout of
#   android_vendor_samsung_hero2lte).  Every file listed in proprietary-files.txt must exist, and
#   must match the SHA256SUMS of the extraction output; sha256 sums are written next to the copies.
set -euo pipefail
SRC=${1:?usage: $0 <extraction output dir> [vendor tree]}
HERE=$(cd "$(dirname "$0")" && pwd)
VENDOR=${2:-$(cd "$HERE/../../.." && pwd)/vendor/samsung/hero2lte}
DST=$VENDOR/proprietary
[ -f "$VENDOR/hero2lte-vendor.mk" ] || { echo "ERROR: $VENDOR is not the hero2lte vendor tree" >&2; exit 1; }
if command -v sha256sum >/dev/null; then SUM="sha256sum"; else SUM="shasum -a 256"; fi
[ -f "$SRC/SHA256SUMS" ] && (cd "$SRC" && $SUM -c --quiet SHA256SUMS) || { echo "ERROR: $SRC/SHA256SUMS missing or not matching" >&2; exit 1; }
grep -v '^\s*#' "$HERE/proprietary-files.txt" | sed '/^\s*$/d' | while IFS=: read -r from to; do
	[ -f "$SRC/$from" ] || { echo "ERROR: missing $SRC/$from" >&2; exit 1; }
	mkdir -p "$DST/$(dirname "$to")"
	cp "$SRC/$from" "$DST/$to"
	echo "  $to"
done
(cd "$DST" && find . -type f ! -name SHA256SUMS | LC_ALL=C sort | xargs $SUM > SHA256SUMS)
echo "done: $DST"
