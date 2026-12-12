# Vela 1.0 verification record

The release targets the original P105 Wi-Fi model. Tests used disposable profiles, ARMv7 Alpine userspace under QEMU, a headless labwc compositor and a separate ARM VM for Codex sandbox checks. No live OpenAI credentials, user projects or real power data were used.

| Area | Observed result |
| --- | --- |
| Shell, portrait and landscape | Host and Cortex-A9 ARM suites passed hit testing, editor bounds, Unicode save and deletion, calculator arithmetic and errors, timer settings, six installs, launches and confirmed removals. |
| Lock | Cancelled drags, successful unlock, charging schedule, deadline and screen-off sleep passed. |
| Tools | Host and ARM passed distance, temperature, swap, signed values, weight, drawing bounds, 10,000 points, undo, clear and all four Focus durations including pause, resume and expiration. |
| Games | Host and ARM passed 50 shuffles of Pairs, 999 solvable Glow boards and Trio solo, win, draw and restart checks. |
| Distribution | All six modules were retrieved by the ARM HTTPS client. All six unmodified packages matched the embedded digests and all six one-byte mutations were rejected. |
| SDK | Generated a counter from the template, replayed three taps, checked both layouts and built an ARMv7 hard-float module with run exported. |
| Codex | In a network-disabled ARM container, the real CLI app server accepted the touch client's request, streamed a local test reply, listed the saved thread and restored the exchange. A signed-out voice attempt failed closed. A separate ARM VM exercised restricted workspace writes and a local scripted tool turn. See [the VM log](devices/a5/tools/desktop/mini/port/vm/verified.txt). |
| Dictation | Host and ARM checked transcript decoding, failure responses and size limits. |
| Browser | An ARM WebKit process under velaweb rendered a self-contained page in headless labwc. JavaScript updated its text and a pointer click changed the button to 42. The container had no network. |
| Keyboard | No duplicate on rapid toggles. Landscape and portrait used the expected bottom 220 and 300 pixels, with hide, show and close confirmed. |
| Installer | The Alpine ARM preflight loaded the CLI and rendered Calculator. A disposable installation backed up existing Settings, created Projects and restored the original autostart on rollback. |
| Site | Five pages rendered at widths 390, 768, 1024 and 1360. Store filter counts and expandable instructions passed. The PDF was rendered and checked across 18 pages. |

## Run the tests

Follow the [build notes](devices/a5/tools/desktop/mini/README.md) first. For the following commands, set CROSS and ARM_RUN to absolute paths and CASCADIA_ROOT to a trusted extracted P105 desktop root. The assistant test needs the ARM image built from scripts/Dockerfile and ARM binfmt. Use a developer account.

```sh
tests/apps.sh
tests/assistant.sh
python3 tests/test-desktop-session.py --root "$CASCADIA_ROOT"
python3 scripts/catalog.py
python3 docs/install.py --verify-only
```

The ARM test for the public HTTPS catalog uses the generated protocol sources and embedded release hashes.

```bash
b="$PWD/devices/a5/build/mini/arm"
m="$PWD/devices/a5/tools/desktop/mini"
"$CROSS" -Os -I"$b" -I"$m" tests/fetch.c "$b"/{layer-shell,xdg-shell,foreign}.c -o "$b/fetch"
"$ARM_RUN" "$b/fetch"
```

## Hardware acceptance still required

1. Check the board and free space, run the installer with --check, save the recovery path and start a fresh labwc session. Verify existing network and input services and test restoration with a known working SSH connection.
2. Open every dock and library entry. Test physical Power, Home, swipe, double tap on and off, and both timeouts. Measure wake latency, memory, CPU and power on battery. The dark screen alone does not prove digitizer rails are off.
3. Test Wi-Fi reconnect, time correction, Bluetooth pairing and sound using real accessories. Test the optional driver build separately from the desktop.
4. Run mini-check on the target kernel. Verify the microphone with arecord -l. Use an owner-controlled sign-in for the browser, a live workspace edit, transcription and sign-out. Verify that closing the heavy apps releases memory. Treat the device as a single-user system.

Performance figures for the physical iPad and live service compatibility remain unmeasured.
