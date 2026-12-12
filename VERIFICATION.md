# Vela 1.0.1 verification record

The release targets the original P105 Wi-Fi model. Tests used disposable profiles, ARMv7 Alpine userspace under QEMU, a headless labwc compositor and a separate ARM VM for Codex sandbox checks. No live OpenAI credentials, user projects or real power data were used.

| Area | Observed result |
| --- | --- |
| Shell, portrait and landscape | Host and Cortex-A9 ARM suites passed hit testing, editor bounds, Unicode save and deletion, calculator arithmetic and errors, timer settings, six installs, launches and confirmed removals. |
| Lock | Cancelled drags, successful unlock, charging schedule, deadline and screen-off sleep passed. |
| Tools | Host and ARM passed distance, temperature, swap, signed values, weight, drawing bounds, 10,000 points, undo, clear and all four Focus durations including pause, resume and expiration. |
| Games | Host and ARM passed 50 shuffles of Pairs, 999 solvable Glow boards and Trio solo, win, draw and restart checks. |
| Distribution | All six modules were retrieved by the ARM HTTPS client. All six unmodified packages matched the embedded digests and all six one-byte mutations were rejected. |
| SDK | Generated a counter from the template, replayed three taps, checked both layouts and built an ARMv7 hard-float module with run exported. The standalone archive passed a new project, Zig cross-build, ARM render, wrong-machine rejection and previous-file preservation. The live desktop player handled three pointer clicks. Scripted SDL events verified rotation, both screenshot dimensions and exit. |
| Codex | In a network-disabled ARM container, the real CLI app server accepted the touch client's request, streamed a local test reply, listed the saved thread and restored the exchange. A signed-out voice attempt failed closed. The same touch client ran against the unprivileged CLI inside a 512 MiB ARM VM. A scripted tool request wrote arm-test.txt in Projects and the client reopened the thread. [VM transcript](tests/workspace-vm.txt). See [the VM log](devices/a5/tools/desktop/mini/port/vm/verified.txt). |
| Dictation | Host and ARM checked transcript decoding, failure responses and size limits. |
| Browser | An ARM WebKit process under velaweb rendered a self-contained page in headless labwc. JavaScript updated its text and a pointer click changed the button to 42. The first test used an isolated network. A separate networked test loaded the published Pages site and selected the Games filter. In the 1.0.1 build Vela Web followed the authentication redirects and loaded the OpenAI sign-in form. The ARM emulation container used 466 MiB during this check. This includes emulation overhead and is not an iPad memory measurement. No credentials were entered. |
| Keyboard | No duplicate on rapid toggles. Landscape and portrait used the expected bottom 220 and 300 pixels, with hide, show and close confirmed. |
| Installer | The Alpine ARM preflight loaded the CLI and rendered Calculator. A disposable installation backed up existing Settings, created Projects and restored the original autostart on rollback. A loopback OpenSSH guest tested the host installer. An ARM guest ran the on-device download. Both used a board identification fixture because Docker supplies no P105 device tree. |
| Site | Five pages rendered at widths 390, 768, 1024 and 1360. Store filter counts and expandable instructions passed. The PDF was rendered and checked across 18 pages. |

The P105 kernel and device tree [compiled with the Vela overlay](kernel/BUILD.md). The separate Mesa overlay was source-tested only.

## Run the tests

Follow the [build notes](devices/a5/tools/desktop/mini/README.md) first. For the following commands, set CROSS and ARM_RUN to absolute paths and CASCADIA_ROOT to a trusted extracted P105 desktop root. The assistant test needs the ARM image built from scripts/Dockerfile and ARM binfmt. Use a developer account.

```sh
tests/apps.sh
tests/player.sh
tests/assistant.sh
python3 tests/test-desktop-session.py --root "$CASCADIA_ROOT"
python3 scripts/catalog.py
python3 docs/install.py --verify-only
```

The full-system test requires the checked netboot inputs from the port directory. Build the image from the port/vm Dockerfile as vela-virt:local and run tests/workspace-vm.sh with the directory containing the two checked VM files.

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
