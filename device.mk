# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: Galaxy S7 edge (SM-G935F, hero2lte) device configuration (LineageOS 24.0).
# Android from the microSD card; the screen with Mesa panfrost (Mali-T880) and drm_hwcomposer on
# the Theseus DECON/DSIM/S6E3HF4 kernel driver.  Modelled on device/samsung/i9100 and device/samsung/t03g; every item here
# either is needed or was needed on the GT-I9100 to get past a crash on the way (noted at each item).

PRODUCT_USE_DYNAMIC_PARTITIONS := true

# ---------------------------------------------------------------- proprietary files (vendor/samsung/hero2lte)
# Wi-Fi/Bluetooth firmware (BCM4359 C0, Murata): brcmfmac and btbcm load it from /vendor/firmware
$(call inherit-product, vendor/samsung/hero2lte/hero2lte-vendor.mk)

# ---------------------------------------------------------------- first-stage mount, init
# Android 17 reads the first-stage fstab only from the ramdisk; with boot header v4 it lives in
# the vendor ramdisk.  The same file is installed on /vendor for second stage.
PRODUCT_COPY_FILES += \
    device/samsung/hero2lte/rootdir/etc/fstab.hero2lte:$(TARGET_COPY_OUT_VENDOR_RAMDISK)/first_stage_ramdisk/fstab.hero2lte \
    device/samsung/hero2lte/rootdir/etc/fstab.hero2lte:$(TARGET_COPY_OUT_VENDOR)/etc/fstab.hero2lte \
    device/samsung/hero2lte/rootdir/etc/init.hero2lte.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.hero2lte.rc \
    device/samsung/hero2lte/rootdir/etc/init.hero2lte.usb.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.hero2lte.usb.rc \
    device/samsung/hero2lte/rootdir/etc/ueventd.hero2lte.rc:$(TARGET_COPY_OUT_VENDOR)/etc/ueventd.rc \
    device/samsung/hero2lte/rootdir/bin/theseus-audio-defaults.sh:$(TARGET_COPY_OUT_VENDOR)/bin/theseus-audio-defaults.sh

# tinymix for the default mixer routes (rootdir/bin/theseus-audio-defaults.sh)
PRODUCT_PACKAGES += \
    tinymix.vendor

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
PRODUCT_AAPT_CONFIG := normal
PRODUCT_AAPT_PREF_CONFIG := xxxhdpi
PRODUCT_VENDOR_PROPERTIES += \
    ro.sf.lcd_density=640

# ---------------------------------------------------------------- graphics
# The stack of the GT-I9100, with panfrost instead of lima:
#   KMS:        exynosdrm (Exynos 8890 DECON + DSIM + S6E3HF4 panel), kernel modules loaded in the
#               second stage (the module list staged with the kernel)
#   GLES:       upstream Mesa (external/mesa, Theseus local manifest), gallium panfrost (Mali-T880,
#               Midgard v5, GLES 3.1) + softpipe (CPU), built by Mesa's android/Android.mk
#               (BoardConfig.mk)
#   allocator:  minigbm with the exynos dumb backend (theseus android/patches/external/minigbm:
#               dumb buffers on the exynosdrm card node, and the allocator drops DRM master so that
#               drm_hwcomposer gets it; both from the GT-I9100, the DRM driver name is "exynos" here
#               too).  panfrost imports the buffers through dma-buf.
#   composer:   drm_hwcomposer on exynosdrm.  No vendor.hwc.drm.device: the card numbers depend on
#               probe order, and drm_hwcomposer skips cards without display resources (panfrost).
# GPU or CPU: vendor.mesa.libgl.always.software (Mesa's LIBGL_ALWAYS_SOFTWARE, src/util/os_misc.c)
# is true here, so by default Mesa renders with softpipe and panfrost is not even loaded.  The boot
# image packed with THESEUS_GPU=1 has androidboot.theseus.gpu=1 on the command line, and then
# init.hero2lte.rc loads panfrost and sets the property to false.  Reason: our kernel has no
# power-domain driver for the G3D block, so the GPU only works if S-Boot left the domain on; that
# has to be checked read-only first (the G3D power status in the PMU).  The property can also be
# changed at run time for a test (then stop; start).
# ro.opengles.version 196609 = GLES 3.1 (panfrost on Midgard v5; what softpipe reports is not checked).
PRODUCT_PACKAGES += \
    libEGL_mesa \
    libGLESv1_CM_mesa \
    libGLESv2_mesa \
    libgallium_dri \
    android.hardware.graphics.allocator-service.minigbm \
    mapper.minigbm \
    com.android.hardware.graphics.composer.drm_hwcomposer

PRODUCT_VENDOR_PROPERTIES += \
    ro.hardware.egl=mesa \
    ro.opengles.version=196609 \
    vendor.mesa.libgl.always.software=true

# ---------------------------------------------------------------- health
# BatteryService needs a health HAL (the GT-I9100 used the AOSP example until it got its own).
# No power supply driver is loaded yet (MAX77854 comes later), so the example finds no battery.
# BatteryService should not shut down a device without a battery (not checked against the
# android-17.0.0_r1 source yet).
PRODUCT_PACKAGES += \
    android.hardware.health-service.example

# ---------------------------------------------------------------- debug builds
# adb root without the developer options toggle (rootdir/etc/init.theseus-debug.rc)
ifneq (,$(filter userdebug eng,$(TARGET_BUILD_VARIANT)))
PRODUCT_COPY_FILES += \
    device/samsung/hero2lte/rootdir/etc/init.theseus-debug.rc:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/init/theseus-debug.rc
endif

# ---------------------------------------------------------------- power
# Android 17's HintManagerService assumes a power HAL (GT-I9100: system_server crashed without
# one).  Ours (power/) does what the AOSP example did not: a short minimum-frequency boost of both
# clusters on every touch (Boost::INTERACTION) and during app starts (Mode::LAUNCH), within the
# operating points and below the thermal limit; hint sessions are reported unsupported.
PRODUCT_PACKAGES += \
    android.hardware.power-service.hero2lte

# ---------------------------------------------------------------- audio (placeholder)
# AOSP example AIDL HAL (APEX) with a minimal policy, as on the GT-I9100: without a registered
# IModule/default, system_server waits forever in StartAudioService (the HAL registers its
# modules from the policy file even without a sound card).  The CS47L91/MAX98506 card is loaded
# as a module; rootdir/bin/theseus-audio-defaults.sh sets its mixer routes.
PRODUCT_PACKAGES += \
    com.android.hardware.audio
$(call inherit-product, hardware/interfaces/audio/aidl/default/audio_effects.mk)
$(call soong_config_set_bool,frameworks_av,use_aosp_r_submix_audio_policy_configuration,true)
$(call soong_config_set_bool,frameworks_av,use_aosp_audio_policy_volumes,true)
PRODUCT_PACKAGES += \
    aosp_r_submix_audio_policy_configuration.xml \
    aosp_audio_policy_volumes.xml
# AOSP's default_volume_tables.xml with a flatter speaker curve (rootdir/etc/default_volume_tables.xml)
PRODUCT_COPY_FILES += \
    device/samsung/hero2lte/rootdir/etc/default_volume_tables.xml:$(TARGET_COPY_OUT_VENDOR)/etc/default_volume_tables.xml \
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

# ---------------------------------------------------------------- Bluetooth (BCM4359 C0, hci_uart + btbcm)
# The kernel brings up hci0 (hci_uart's BCM serdev driver loads BCM4359C0.samsung,hero2lte.hcd
# from /vendor/firmware); the AOSP default HAL takes it over through an HCI user channel socket
# (hardware/interfaces/bluetooth/aidl/default), as on the GT-I9100.
PRODUCT_PACKAGES += \
    android.hardware.bluetooth-service.default
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.bluetooth.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.bluetooth.xml \
    frameworks/native/data/etc/android.hardware.bluetooth_le.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.bluetooth_le.xml

# ---------------------------------------------------------------- Wi-Fi (BCM4359 C0, brcmfmac)
# No vendor Wi-Fi HAL (BoardConfig.mk): wificond and wpa_supplicant over nl80211 on wlan0.
# No Wi-Fi Direct feature declared (not tested on this chip with mainline brcmfmac).
PRODUCT_PACKAGES += \
    wpa_supplicant
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.wifi.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.wifi.xml \
    device/samsung/hero2lte/rootdir/etc/wifi/wpa_supplicant.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant.conf
PRODUCT_VENDOR_PROPERTIES += \
    wifi.interface=wlan0

# ---------------------------------------------------------------- lights
# Touch key LEDs and the MAX77854 RGB status LED (light/lights.cpp).  Without it the touch key LEDs
# never turned on (the ABOV driver starts them off and Android did not know they exist).  Panel
# backlight only once the S6E3HF4 driver registers a backlight device.
PRODUCT_PACKAGES += \
    android.hardware.light-service.hero2lte

# ---------------------------------------------------------------- vibrator
# MAX77854 haptic motor through the kernel's force-feedback input device (vibrator/), as on the
# GT-I9100.  Without it nothing ever drove the motor.
PRODUCT_PACKAGES += \
    android.hardware.vibrator-service.hero2lte
