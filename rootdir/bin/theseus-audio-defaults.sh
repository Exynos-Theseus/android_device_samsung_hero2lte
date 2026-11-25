#!/vendor/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Wilson Ying <wilson@exynos-theseus.org>
#
# SM-G935F (hero2lte): default mixer routes of the CS47L91 card, set once at boot.  The kernel
# machine driver sets no default route and the AOSP example audio HAL sets no mixer controls, so
# without this the PCM device plays and records silence.  Values are the ones that worked on the
# phone under postmarketOS:
#   speaker:  AIF1 RX -> AIF4 (MAX98506 amplifier), 0 dB, amplifier volume 18 (of 20; the stock
#             value is 20).  Chosen by ear on the phone: -12 dB / 1 was far too quiet.
#             There is no stock DSP speaker protection: avoid long playback at full volume.
#   main mic: IN1 digital, right channel -> AIF1 TX
T=/vendor/bin/tinymix
i=0
while [ ! -e /dev/snd/controlC0 ] && [ $i -lt 30 ]; do sleep 1; i=$((i + 1)); done
if [ ! -e /dev/snd/controlC0 ]; then
	echo "theseus-audio: no sound card after ${i} s" > /dev/kmsg
	exit 0
fi
set_ctl() {
	if $T "$1" "$2" > /dev/null 2>&1; then
		echo "theseus-audio: $1 = $2" > /dev/kmsg
	else
		echo "theseus-audio: failed to set $1 = $2" > /dev/kmsg
	fi
}
set_ctl 'Speaker Volume' 18
set_ctl 'AIF4TX1 Input 1 Volume' 32
set_ctl 'AIF4TX2 Input 1 Volume' 32
set_ctl 'AIF4TX1 Input 1' AIF1RX1
set_ctl 'AIF4TX2 Input 1' AIF1RX2
set_ctl 'SPK Switch' 1
set_ctl 'IN1 Mode' Digital
set_ctl 'AIF1TX1 Input 1' IN1R
set_ctl 'AIF1TX2 Input 1' IN1R
