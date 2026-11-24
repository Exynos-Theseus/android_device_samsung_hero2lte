# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: LineageOS 24.0 (android-17.0.0_r1) for the Samsung Galaxy S7 edge (SM-G935F)
# 64-bit only, dynamic partitions, system on the microSD card

# 64-bit only userspace (BoardConfig.mk has no second architecture); must come first
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base_telephony.mk)
# Mainline modules from source (no prebuilt Google APEXes)
MODULE_BUILD_FROM_SOURCE ?= true

$(call inherit-product, device/samsung/hero2lte/device.mk)

# Development only: adb must work before the "Allow USB debugging?" dialog can be answered on the
# phone (there is no display yet).  Lineage's common.mk otherwise sets ro.adb.secure=1 and, for
# userdebug, PRODUCT_NOT_DEBUGGABLE_IN_USERDEBUG (ro.debuggable=0, no adb root).  Must precede the
# common_mini_phone.mk inherit below, which evaluates it.
WITH_ADB_INSECURE := true

# LineageOS: minimal phone (fewer apps on a microSD-card system)
$(call inherit-product, vendor/lineage/config/common_mini_phone.mk)

# Boot animation size
TARGET_SCREEN_HEIGHT := 2560
TARGET_SCREEN_WIDTH := 1440

PRODUCT_NAME := lineage_hero2lte
PRODUCT_DEVICE := hero2lte
PRODUCT_BRAND := samsung
PRODUCT_MANUFACTURER := samsung
PRODUCT_MODEL := SM-G935F
