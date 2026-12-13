#!/usr/bin/env python3
"""Adapt the Vela kernel export for a second, capture-only ASoC driver."""
import hashlib
import pathlib
import sys

here = pathlib.Path(__file__).resolve().parent
src = pathlib.Path(sys.argv[1]) / "patches/files/sound/soc"
out = pathlib.Path(sys.argv[2])
pins = {
    "apple/s5l-audio.c": "bfb344fcc59c74246a689c0f1f66f1f83233873713b63a2ee617e7f2b973a494",
    "codecs/cs42l81.c": "81ed7a339b5b2e1db0e4b3b50eebb9d428125af184128f9633bdd9c88b2d1755",
    "codecs/cs42l81-power.h": "de71ba92e13590ba488b94edebb2036da335dc37ac15755f81b64680e881c8ae",
}
for file, expected in pins.items():
    if hashlib.sha256((src / file).read_bytes()).hexdigest() != expected:
        sys.exit(f"Unexpected {file}. Use the pinned Vela export.")
out.mkdir(parents=True, exist_ok=True)
audio = (src / "apple/s5l-audio.c").read_text()
codec = (src / "codecs/cs42l81.c").read_text()
if audio.count('"apple,p105-i2s0-capture"') != 1 or "iPadMiniMic" not in audio:
    sys.exit("Apply Vela's P105 microphone series before building the module")
# Leave the existing speaker card and driver registered. Give the separate
# capture card, platform driver, and component their own names.
audio = audio.replace('"s5l-audio-card"', '"vela-mic-card"').replace('"s5l-audio"', '"vela-mic"')
audio = audio[:audio.index("module_init(s5l_audio_init);")]
audio = "".join(line for line in audio.splitlines(True)
                if not line.startswith("MODULE_DEVICE_TABLE")
                and '.compatible = "apple,s5l' not in line)
codec = codec[:codec.index("module_spi_driver(p105_driver);")]
codec = "".join(line for line in codec.splitlines(True)
                if not line.startswith("MODULE_DEVICE_TABLE"))
if audio.count('.compatible = "') != 1 or audio.count('"vela-mic-card"') != 2:
    sys.exit("Unexpected card registration or match table")
(out / "audio.inc").write_text(audio)
(out / "codec.inc").write_text(codec)
for path in (here / "vela_p105_mic.c", src / "codecs/cs42l81-power.h"):
    (out / path.name).write_bytes(path.read_bytes())
(out / "Makefile").write_text("obj-m := vela_p105_mic.o\n")
