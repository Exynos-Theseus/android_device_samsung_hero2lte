# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# Exynos Theseus: Samsung Galaxy S7 edge (SM-G935F, hero2lte), Exynos 8890, LineageOS 24.0 (Android 17)
#
# Android from the microSD card.  Only the four Cortex-A53 cores are used (the
# kernel's device tree has no Mongoose cores), the internal UFS storage is never used (the kernel
# has no UFS driver and its device tree no UFS node), SELinux is permissive, no AVB, no encryption.
# Graphics: Mesa panfrost + drm_hwcomposer + minigbm (graphics section).
#
# Boot: Samsung's S-Boot only loads Android boot images of header version 0 from BOOT or RECOVERY.
# The build makes a standard boot image v4 + vendor_boot; the Theseus packer (outside the Android
# build) turns them into a v0 image for the BOOT or RECOVERY partition
# whose "kernel" is the Theseus loader followed by the device tree and the arm64 Image, and whose
# ramdisk is the vendor ramdisk followed by the generic ramdisk.  The command line below ends up in
# the device tree's /chosen/bootargs; S-Boot's own command line is not passed on.  A normal power-on
# boots this Android; the recovery key combination boots RECOVERY, which keeps the pmOS system.
#
# Kernel: the source is synced to kernel/samsung/hero2lte as Lineage expects, but the build uses
# a prebuilt Image with its modules and device trees (THESEUS_KERNEL_DIR), built reproducibly from
# that source (theseus_hero2lte_defconfig) outside the Android build, as on the GT-I9100.

DEVICE_PATH := device/samsung/hero2lte
THESEUS_KERNEL_DIR ?= device/samsung/hero2lte-kernel

# ---------------------------------------------------------------- boot device
# The microSD card only (config/sd-card-gpt.txt).  The staged kernel must be the Android build for
# this phone: stage-kernel.sh records that it found no internal storage driver or node.
THESEUS_KERNEL_INTERNAL := $(strip $(shell sed -n 's/^THESEUS_ANDROID_INTERNAL_STORAGE=//p' $(THESEUS_KERNEL_DIR)/input.txt 2>/dev/null))
ifneq ($(THESEUS_KERNEL_INTERNAL),none)
$(error $(THESEUS_KERNEL_DIR) is not a hero2lte Android kernel staged by stage-kernel.sh (THESEUS_ANDROID_INTERNAL_STORAGE="$(THESEUS_KERNEL_INTERNAL)"))
endif

# ---------------------------------------------------------------- CPU (64-bit only)
# The Cortex-A53 cores run AArch32 too, but this build has no 32-bit userspace: nothing in it
# needs one, and it halves the native code to build.
TARGET_ARCH := arm64
TARGET_ARCH_VARIANT := armv8-a
TARGET_CPU_ABI := arm64-v8a
TARGET_CPU_VARIANT := cortex-a53
TARGET_CPU_VARIANT_RUNTIME := cortex-a53

TARGET_BOARD_PLATFORM := exynos8890
TARGET_BOOTLOADER_BOARD_NAME := hero2lte
TARGET_NO_BOOTLOADER := true
TARGET_NO_RADIOIMAGE := true

# ---------------------------------------------------------------- A/B: off
# Android 17 defaults AB_OTA_UPDATER to true when it is not set.  There is one BOOT partition for
# Android (RECOVERY holds pmOS) and the partition table of the phone is never changed.
AB_OTA_UPDATER := false

# ---------------------------------------------------------------- kernel
TARGET_KERNEL_SOURCE := kernel/samsung/hero2lte
TARGET_KERNEL_CONFIG := theseus_hero2lte_defconfig
BOARD_KERNEL_IMAGE_NAME := Image
TARGET_FORCE_PREBUILT_KERNEL := true
TARGET_PREBUILT_KERNEL := $(THESEUS_KERNEL_DIR)/Image

# Boot image v4 + vendor_boot (input of the Theseus packer, see the top).  The addresses below are
# only recorded in the headers: S-Boot puts the kernel at 0x80080000 + a random multiple of 16 KiB
# and the ramdisk at 0x89000000, and the Theseus loader moves the Image and the device tree to
# fixed addresses.
BOARD_BOOT_HEADER_VERSION := 4
BOARD_KERNEL_BASE := 0x80000000
BOARD_KERNEL_PAGESIZE := 4096
BOARD_KERNEL_OFFSET := 0x00080000
BOARD_RAMDISK_OFFSET := 0x09000000
BOARD_KERNEL_TAGS_OFFSET := 0x0a000000
BOARD_MKBOOTIMG_ARGS += --header_version $(BOARD_BOOT_HEADER_VERSION)
BOARD_MKBOOTIMG_ARGS += --kernel_offset $(BOARD_KERNEL_OFFSET) --ramdisk_offset $(BOARD_RAMDISK_OFFSET)
BOARD_MKBOOTIMG_ARGS += --tags_offset $(BOARD_KERNEL_TAGS_OFFSET)
BOARD_INCLUDE_DTB_IN_BOOTIMG := true
BOARD_PREBUILT_DTBIMAGE_DIR := $(THESEUS_KERNEL_DIR)/dtb
# Both ramdisks LZ4 (legacy frame format), the kernel has RD_LZ4
BOARD_RAMDISK_USE_LZ4 := true

# Kernel command line (written into /chosen/bootargs by the packer, which refuses a command line
# without the boot device, the three *_ignore_unused or with any mention of UFS).
#   - console=tty0 + fbcon on S-Boot's frame buffer: the only place to see kernel and init messages
#     (no UART); consoleblank=0 keeps it on
#   - clk_ignore_unused pd_ignore_unused regulator_ignore_unused: as on every pmOS boot so far; the
#     clock, power-domain and regulator trees are not complete enough to turn off what looks unused
#   - cma=512M: every graphics buffer is a contiguous exynosdrm dumb buffer (minigbm's exynos
#     backend; the DECON has no System MMU in our device tree) and one 1440x2560 RGBA buffer is 14.1 MiB:
#     SurfaceFlinger's client target, the boot animation and each full-screen window take three
#     of them.  pmOS used 128M with the fbdev console only.  The kernel places it below 4 GiB
#     (DMA32), where the DECON's 32-bit address register reaches
#   - boot_devices: the microSD controller (dw_mmc at 15740000 under soc@0), whose GPT partitions
#     appear in /dev/block/by-name
#   - panic=0 + androidboot.init_fatal_panic=true: a kernel panic or a fatal init error stays on the
#     screen to be photographed instead of rebooting (the battery is not removable: hold
#     Volume Down + Power for about 7 seconds to restart)
BOARD_KERNEL_CMDLINE := console=tty0 loglevel=7 printk.devkmsg=on consoleblank=0
BOARD_KERNEL_CMDLINE += clk_ignore_unused pd_ignore_unused regulator_ignore_unused cma=512M
BOARD_KERNEL_CMDLINE += panic=0 androidboot.init_fatal_panic=true
BOARD_KERNEL_CMDLINE += androidboot.hardware=hero2lte
BOARD_KERNEL_CMDLINE += androidboot.boot_devices=soc@0/15740000.mmc
BOARD_KERNEL_CMDLINE += androidboot.selinux=permissive
# Fixed, made-up serial number (never the phone's real one): adb on macOS ignores a device with an
# empty serial string, and nothing passes the real one through our loader
BOARD_KERNEL_CMDLINE += androidboot.serialno=THESEUS935F
# Wi-Fi/BT firmware lives in /vendor/firmware/brcm (vendor repo); the kernel's direct loader only
# looks in /lib/firmware and friends otherwise
BOARD_KERNEL_CMDLINE += firmware_class.path=/vendor/firmware

# Modules: staged and dependency-closed by stage-kernel.sh (uncompressed .ko files).  The first stage
# is empty (everything needed to boot is built in); the second stage has the display pipeline.
# vendor-modules.list also holds modules that are installed but not in modules.load (panfrost:
# loaded by init.hero2lte.rc only with androidboot.theseus.gpu=1).
BOARD_VENDOR_RAMDISK_KERNEL_MODULES := \
    $(addprefix $(THESEUS_KERNEL_DIR)/modules/,$(strip $(shell cat $(THESEUS_KERNEL_DIR)/vendor-ramdisk-modules.list 2>/dev/null)))
BOARD_VENDOR_RAMDISK_KERNEL_MODULES_LOAD := $(strip $(shell cat $(THESEUS_KERNEL_DIR)/vendor-ramdisk-modules.load 2>/dev/null))
BOARD_VENDOR_KERNEL_MODULES := \
    $(addprefix $(THESEUS_KERNEL_DIR)/modules/,$(strip $(shell cat $(THESEUS_KERNEL_DIR)/vendor-modules.list 2>/dev/null)))
BOARD_VENDOR_KERNEL_MODULES_LOAD := $(strip $(shell cat $(THESEUS_KERNEL_DIR)/vendor-modules.load 2>/dev/null))

# ---------------------------------------------------------------- partitions (microSD card GPT)
# boot.img (kernel + generic ramdisk) and vendor_boot.img are never written anywhere as they are;
# the sizes only make the build stop early if they grow: the packed v0 image (loader + device tree
# + Image + both ramdisks) has to fit the 40 MiB BOOT partition (the packer checks that exactly).
BOARD_FLASH_BLOCK_SIZE := 131072
BOARD_BOOTIMAGE_PARTITION_SIZE := 41943040          # 40 MiB
BOARD_VENDOR_BOOTIMAGE_PARTITION_SIZE := 8388608    # 8 MiB
BOARD_SUPER_PARTITION_SIZE := 4294967296            # 4096 MiB
BOARD_SUPER_PARTITION_GROUPS := theseus_dynamic_partitions
BOARD_THESEUS_DYNAMIC_PARTITIONS_SIZE := 4290772992 # 4096 MiB - 4 MiB (LP metadata)
BOARD_THESEUS_DYNAMIC_PARTITIONS_PARTITION_LIST := system system_ext product vendor odm

TARGET_COPY_OUT_SYSTEM_EXT := system_ext
TARGET_COPY_OUT_PRODUCT := product
TARGET_COPY_OUT_VENDOR := vendor
TARGET_COPY_OUT_ODM := odm

BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := erofs
BOARD_SYSTEM_EXTIMAGE_FILE_SYSTEM_TYPE := erofs
BOARD_PRODUCTIMAGE_FILE_SYSTEM_TYPE := erofs
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := erofs
BOARD_ODMIMAGE_FILE_SYSTEM_TYPE := erofs
BOARD_EROFS_COMPRESSOR := lz4hc

BOARD_USES_METADATA_PARTITION := true
# metadata is ext4 (written by the SD-card tool); userdata is f2fs, formatted at first boot
TARGET_USERIMAGES_USE_EXT4 := true
TARGET_USERIMAGES_USE_F2FS := true
BOARD_USERDATAIMAGE_FILE_SYSTEM_TYPE := f2fs
BOARD_USERDATAIMAGE_PARTITION_SIZE := 1073741824

# ---------------------------------------------------------------- recovery: none
# RECOVERY holds pmOS (the debugging system), entered with the key combination.
TARGET_NO_RECOVERY := true
TARGET_OTA_ASSERT_DEVICE := hero2lte,SM-G935F

# ---------------------------------------------------------------- verified boot: off
# No dtbo and no vbmeta partition: S-Boot does not verify what it loads into our loader, and the
# phone has no tamper-proof rollback storage we could use, so AVB could only ever be unlocked.
BOARD_AVB_ENABLE := false

-include vendor/samsung/hero2lte/BoardConfigVendor.mk

# ---------------------------------------------------------------- graphics: Mesa panfrost
# Upstream Mesa (external/mesa, pinned in the Theseus local manifest) built by its own
# android/Android.mk: meson with AOSP's clang, the path AOSP allowlists for Android.mk (as on the
# GT-I9100; the build host needs meson >= 1.4 and mako).
#   panfrost: the Mali-T880 (Midgard v5, GLES 3.1).  Since Mesa 25 its internal shaders are OpenCL C
#             compiled at build time (src/panfrost/libpan), which needs mesa_clc, vtn_bindgen2 and
#             panfrost_compile on the build machine.  Mesa's Android.mk builds without LLVM
#             (-Dllvm=disabled), so they come from a native build of the same Mesa source
#             (installed in /usr/local/bin, which Android.mk puts on meson's PATH) and are found
#             with mesa-clc=system and precomp-compiler=system (see Mesa's Android build
#             documentation).
#   softpipe: CPU renderer: the default until the G3D check allows the GPU, the debug switch
#             afterwards, and Mesa's fallback when panfrost fails to initialize, so always check
#             the renderer string after boot
# kmsro (exynos KMS + panfrost render node) is built along with panfrost.
BOARD_MESA3D_USES_MESON_BUILD := true
BOARD_MESA3D_GALLIUM_DRIVERS := panfrost softpipe
BOARD_MESA3D_VULKAN_DRIVERS :=
BOARD_MESA3D_MESON_ARGS := -Dmesa-clc=system -Dprecomp-compiler=system

# ---------------------------------------------------------------- SELinux, VINTF
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/vendor
DEVICE_MANIFEST_FILE += $(DEVICE_PATH)/vintf/manifest.xml

# ---------------------------------------------------------------- Wi-Fi (BCM4359 C0, brcmfmac over PCIe)
# As on the GT-I9100: no vendor Wi-Fi HAL; the framework's HAL-less path uses wlan0 from
# wifi.interface (packages/modules/Wifi WifiNative.handleIfaceCreationWhenVendorHalNotSupported).
# wpa_supplicant over nl80211, no private driver library (brcmfmac has no Android driver commands),
# so the build uses its stub.  The unified rc entry installs the AIDL supplicant service rc.
BOARD_WPA_SUPPLICANT_DRIVER := NL80211
WPA_SUPPLICANT_VERSION := VER_0_8_X
WIFI_HIDL_UNIFIED_SUPPLICANT_SERVICE_RC_ENTRY := true

# ---------------------------------------------------------------- security patch level
# vendor is built from the same LineageOS tree as system, so it carries the same patch level.
# Without this ro.vendor.build.security_patch is empty and Settings shows "Unknown".
VENDOR_SECURITY_PATCH := $(PLATFORM_SECURITY_PATCH)
