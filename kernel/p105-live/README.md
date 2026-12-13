# Microphone on a running P105

The standard Vela installer leaves the kernel alone. This optional experiment adds a capture card to the original Wi-Fi iPad mini on an existing Cascadia Linux 6.12 kernel. The preferred path for a new kernel is the [integrated driver](../BUILD.md).

The module uses the capture path from [Kukeromo’s Cascadia change](https://github.com/rzxvx/Project-Cascadia/pull/100), with a separate platform name and a capture-only device table. It uses [Linux device tree changesets](https://docs.kernel.org/6.12/devicetree/changesets.html) for the missing P105 connections. The existing speaker card and touchscreen stay bound. The two clock gates, pins, receive controller, SPI bus and codec are specific to this board.

## Reproduce the build

Use the exact prepared kernel tree, generated headers, configuration, symbols and ARM toolchain that produced the installed kernel. It needs module support, dynamic device trees and the original Cascadia audio and SPI dependencies. A matching release string by itself is insufficient. Build outside the source tree. From the root of Vela, set CASCADIA to an upstream Git checkout, KERNEL_BUILD to the matching build directory and WORK to a new private work directory.

```sh
mkdir -p "$WORK"
kernel/apply.sh "$CASCADIA" "$WORK/export"
a5="$WORK/export/devices/a5"
python3 kernel/p105-live/prepare.py "$a5" "$WORK/mic"
make -C "$KERNEL_BUILD" M="$WORK/mic" ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- -j1 modules
cp "$a5/initramfs/etc/asound.conf" kernel/p105-live/start kernel/p105-live/install-tested "$WORK/mic/"
(cd "$WORK/mic" && sha256sum vela_p105_mic.ko > module.sha256)
```

Only transfer the locally built module, checksum, ALSA file and two scripts to a private directory on the matching P105. Keep a recovery path and a copy of the original ALSA and labwc startup files. An out-of-tree module sets the kernel taint flag. No kernel image, credentials, recordings or firmware are part of this directory.

## Check before enabling startup

On the tablet inspect the board and existing sound cards first. From the staging directory, run the following as root on the matching build. Loading without the activate parameter runs the wiring checks without applying them.

```sh
sha256sum -cs module.sha256
insmod ./vela_p105_mic.ko
rmmod vela_p105_mic
insmod ./vela_p105_mic.ko activate=1
cat /proc/asound/cards
arecord -D plughw:iPadMiniMic,0 -f S16_LE -r 24000 -c 1 -t raw -d 2 /dev/null
```

Confirm playback still works, compare the staged asound.conf to the original, then try the tested configuration with the original safely backed up. Check default capture, input levels and simultaneous playback before enabling persistence. Run `sh install-tested /absolute/path/to/original-asound.conf` from the staging directory only after testing. The script installs under /usr/local/libexec/vela-p105-mic and appends one guarded startup line. It records checksums for the local kernel notes, module and configurations. At startup the helper skips other boards, a different kernel, a system with its own microphone driver and local ALSA edits. If the capture driver is already present it leaves that configuration in charge.

## Disable and verify

Create /etc/cascadia/disable-vela-mic to skip the next startup. Restore the saved configuration and remove the added startup line to retire the overlay. A normal boot clears the in-memory changes. Avoid unloading an active sound card.

On the tested P105 the speaker remained card 0 and iPadMiniMic became card 1. Hardware capture worked at 48 kHz stereo and through ALSA conversion at 16 and 24 kHz mono. During simultaneous speaker playback and a four-second recording, the 800 Hz and 1200 Hz test tones measured 38.9 dB and 48.8 dB above the quiet tail. The recording was discarded. The capture device closed and its clock went idle. Repeat startup with the module already loaded passed. A cold boot and authenticated online voice remain untested.
