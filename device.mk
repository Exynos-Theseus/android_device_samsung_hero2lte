# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: Galaxy S7 edge (SM-G935F, hero2lte) device configuration (LineageOS 24.0).
# Android from the microSD card, up to adb.  Modelled on device/samsung/i9100 and
# device/samsung/t03g; every item here either is needed to reach adb or was needed on the GT-I9100
# to get past a crash on the way there (noted at each item).

PRODUCT_USE_DYNAMIC_PARTITIONS := true

# ---------------------------------------------------------------- proprietary files (vendor/samsung/hero2lte)
# Wi-Fi/Bluetooth firmware (BCM4359); not used yet (no Wi-Fi module is loaded)
$(call inherit-product, vendor/samsung/hero2lte/hero2lte-vendor.mk)

# ---------------------------------------------------------------- first-stage mount, init
# Android 17 reads the first-stage fstab only from the ramdisk; with boot header v4 it lives in
# the vendor ramdisk.  The same file is installed on /vendor for second stage.
PRODUCT_COPY_FILES += \
    device/samsung/hero2lte/rootdir/etc/fstab.hero2lte:$(TARGET_COPY_OUT_VENDOR_RAMDISK)/first_stage_ramdisk/fstab.hero2lte \
    device/samsung/hero2lte/rootdir/etc/fstab.hero2lte:$(TARGET_COPY_OUT_VENDOR)/etc/fstab.hero2lte \
    device/samsung/hero2lte/rootdir/etc/init.hero2lte.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.hero2lte.rc \
    device/samsung/hero2lte/rootdir/etc/init.hero2lte.usb.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.hero2lte.usb.rc \
    device/samsung/hero2lte/rootdir/etc/ueventd.hero2lte.rc:$(TARGET_COPY_OUT_VENDOR)/etc/ueventd.rc

# modprobe for the second-stage module list (init.hero2lte.rc)
PRODUCT_PACKAGES += \
    toybox_vendor

# ---------------------------------------------------------------- KeyMint, Gatekeeper (software)
# keystore2 aborts without a TRUSTED_ENVIRONMENT KeyMint (GT-I9100 first boot: "critical process
# 'keystore2' exited 4 times").  The S7's TEE (Trustonic) is not usable from mainline Linux, so
# use AOSP's software implementations (Cuttlefish's APEXes).  Keys are not hardware-protected.
PRODUCT_PACKAGES += \
    com.android.hardware.keymint.rust_nonsecure \
    com.android.hardware.gatekeeper.nonsecure

# ---------------------------------------------------------------- memory (4 GB RAM; AOSP has no xxhdpi-4096 heap file, the xhdpi one is what 4 GB phones use)
$(call inherit-product, frameworks/native/build/phone-xhdpi-4096-dalvik-heap.mk)
PRODUCT_VENDOR_PROPERTIES += \
    dalvik.vm.dex2oat-threads=4 \
    dalvik.vm.boot-dex2oat-threads=4

# Compile everything at build time: first boot must not spend ages in dex2oat on a microSD card
WITH_DEXPREOPT := true
DONT_DEXPREOPT_PREBUILTS := false

# ---------------------------------------------------------------- display
# 1440x2560, 5.5 inch (about 534 dpi): xxxhdpi, as the stock ROM (ro.sf.lcd_density=640).
# No graphics stack yet: surfaceflinger restarts (Mesa panfrost and the Theseus
# DECON/DSIM/S6E3HF4 kernel driver come later).
PRODUCT_AAPT_CONFIG := normal
PRODUCT_AAPT_PREF_CONFIG := xxxhdpi
PRODUCT_VENDOR_PROPERTIES += \
    ro.sf.lcd_density=640

# ---------------------------------------------------------------- debug builds
# adb root without the developer options toggle (rootdir/etc/init.theseus-debug.rc)
ifneq (,$(filter userdebug eng,$(TARGET_BUILD_VARIANT)))
PRODUCT_COPY_FILES += \
    device/samsung/hero2lte/rootdir/etc/init.theseus-debug.rc:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/init/theseus-debug.rc
endif

# ---------------------------------------------------------------- power
# Android 17's HintManagerService assumes a power HAL (GT-I9100: system_server crashed without
# one); the AOSP example HAL is enough for now.
PRODUCT_PACKAGES += \
    android.hardware.power-service.example

# ---------------------------------------------------------------- audio (placeholder)
# AOSP example AIDL HAL (APEX) with a minimal policy, as on the GT-I9100: without a registered
# IModule/default, system_server waits forever in StartAudioService.  No sound card driver is
# loaded yet, so playback just fails; the CS47L91/MAX98506 card comes later.
PRODUCT_PACKAGES += \
    com.android.hardware.audio
$(call inherit-product, hardware/interfaces/audio/aidl/default/audio_effects.mk)
$(call soong_config_set_bool,frameworks_av,use_aosp_r_submix_audio_policy_configuration,true)
$(call soong_config_set_bool,frameworks_av,use_aosp_audio_policy_volumes,true)
$(call soong_config_set_bool,frameworks_av,use_aosp_default_volume_tables,true)
PRODUCT_PACKAGES += \
    aosp_r_submix_audio_policy_configuration.xml \
    aosp_audio_policy_volumes.xml \
    aosp_default_volume_tables.xml
PRODUCT_COPY_FILES += \
    device/samsung/hero2lte/rootdir/etc/audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/bluetooth_audio_policy_configuration_7_0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/bluetooth_audio_policy_configuration_7_0.xml

# ---------------------------------------------------------------- media codecs
# Software codecs only (swcodec APEX), reachable over AIDL: without this the framework looks for
# codec stores over HIDL and finds none (GT-I9100)
PRODUCT_VENDOR_PROPERTIES += \
    media.c2.hal.selection=aidl

# ---------------------------------------------------------------- shared memory: memfd
# Mainline Linux has no ashmem driver; force memfd for every process (GT-I9100: ashmem crashes)
PRODUCT_SYSTEM_PROPERTIES += \
    sys.use_memfd=true

# ---------------------------------------------------------------- USB (adb over configfs)
# dwc3 (glue usb@15400000, core usb@0 with reg 0x0 inside the glue's ranges -> platform device
# 15400000.usb), in peripheral mode through the role switch's default (kernel DTS).  pmOS uses
# the same controller for USB networking on every boot.
PRODUCT_VENDOR_PROPERTIES += \
    sys.usb.controller=15400000.usb \
    sys.usb.configfs=1 \
    persist.sys.usb.config=adb

# ---------------------------------------------------------------- shipping API level
# Not set yet (ro.product.first_api_level defaults to 10000), as on the GT-I9100.

# Build-time kernel VINTF check: off (as on the other Theseus devices).  The kernel's Android
# requirements are checked by the Theseus kernel recipe (reports/config-report.md of the
# ANDROID=1 build), against the 6.12 lists because Android 17's 6.18 lists are empty.
PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false
