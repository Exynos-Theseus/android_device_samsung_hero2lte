# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: Samsung Galaxy S7 edge (SM-G935F, hero2lte), LineageOS 24.0 (Android 17), arm64
PRODUCT_MAKEFILES := \
    $(LOCAL_DIR)/lineage_hero2lte.mk

# lineage-24.0: vendor/lineage/vars/aosp_target_release = cp2a
COMMON_LUNCH_CHOICES := \
    lineage_hero2lte-cp2a-userdebug \
    lineage_hero2lte-cp2a-eng
