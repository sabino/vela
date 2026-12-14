#!/bin/bash
# Exercise Alpine's actual ARM utilities with no sound device and no network.
# Emulate the mini's stereo 48 kHz hardware on both sides of the plug converter.
set -euo pipefail
docker run --rm --memory=600m --memory-swap=768m --cpus=1.25 --network none --platform linux/arm/v7 -i --entrypoint sh "${VELA_IMAGE:-vela-arm-test:local}" -eu <<'ARM'
test ! -e /dev/snd
cat >/tmp/voice.conf <<'CONF'
</usr/share/alsa/alsa.conf>
pcm.!plughw {
  @args [ CARD DEV ]
  @args.CARD { type string }
  @args.DEV { type integer }
  type plug
  slave { pcm "null" rate 48000 channels 2 format S16_LE }
}
pcm.!default {
  type plug
  slave { pcm "null" rate 48000 channels 2 format S16_LE }
}
CONF
export ALSA_CONFIG_PATH=/tmp/voice.conf
timeout 15 arecord -q -D plughw:iPadMiniMic,0 -f S16_LE -r 24000 -c 1 -t raw --buffer-time=120000 -d 1 >/tmp/voice.pcm
test "$(stat -c %s /tmp/voice.pcm)" = 48000
timeout 15 aplay -q -D default -f S16_LE -r 24000 -c 1 -t raw --buffer-time=120000 </tmp/voice.pcm
timeout 15 arecord -q -D plughw:iPadMiniMic,0 -f S16_LE -r 24000 -c 1 -t raw --buffer-time=240000 --period-time=20000 -d 1 >/tmp/movie.pcm
test "$(stat -c %s /tmp/movie.pcm)" = 48000
timeout 15 aplay -q -D default -f S16_LE -r 24000 -c 1 -t raw --buffer-time=120000 --period-time=20000 </tmp/movie.pcm
timeout 15 arecord -q -D plughw:iPadMiniMic,0 -f S16_LE -r 16000 -c 1 -d 8 -t wav >/tmp/clip.wav
test "$(head -c 4 /tmp/clip.wav)" = RIFF
test "$(stat -c %s /tmp/clip.wav)" = 256044
echo "PASS ARM ALSA 24 kHz mono record/playback and eight-second WAV through a 48 kHz stereo null device"
ARM
