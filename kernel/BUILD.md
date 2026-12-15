# P105 build verification

## Optional video drivers

The desktop runs on the original P105 kernel. Hardware H.264 requires the separate VXD390 decoder, its firmware and a working V4L2 media controller. The [VXD port](https://github.com/rzxvx/Project-Cascadia/pull/108) and [M2Scaler](https://github.com/rzxvx/Project-Cascadia/pull/111) share a parent clock. Both proposals also add files outside Cascadia’s list of kernel sources. [media.py](media.py) merges the clock definition, extends the copy list and replays the media device events when starting udev. The source export requests 96 MiB of contiguous memory to accommodate capture buffers and SGX.

The following prepares a new **source export** for reviewing or compiling the drivers. It requires a local Cascadia Git checkout containing the commits pinned in the script. Run from the Vela checkout with `CASCADIA` pointing at that repository.

```sh
out=$(mktemp -d)/source
kernel/apply.sh "$CASCADIA" "$out"
python3 kernel/media.py "$CASCADIA" "$out"
(
    cd "$out/devices/a5"
    for t in tests/test-m2scaler-*.py tests/test-zram-stage2.py tests/test-sgx-reclaim.py
    do python3 "$t" || exit 1
    done
)
```

For a device based on a different Cascadia revision, export that exact revision and apply `kernel/series.sh` followed by `kernel/media.py`. Keep the device's tested storage implementation, boot arguments, device tree, calibration, user access and recovery path. The baseline export above lacks the 32 GB device-specific installation. Never substitute its storage setup for the one on a running tablet.

The driver expects `apple/vxd390-fsa.bin`. The local P105 build used a 40,960-byte image with SHA-256 `ff9316ce892c5ce31627dcb44963ff9f914d2d664cb4ac06319f76a1866bb82e` in the kernel firmware search path at probe time. Device firmware, initialization images, host keys and boot payloads stay private. See the [upstream firmware description](https://github.com/OrchardLinux/tools/pull/227).

Check the resolved Linux configuration with `kernel/check.sh` and confirm `CONFIG_VIDEO_APPLE_H4ISP`, `CONFIG_VIDEO_APPLE_VXD`, `CONFIG_VIDEO_APPLE_M2SCALER`, `CONFIG_MEDIA_CONTROLLER` and `CONFIG_V4L2_H264` are built in. Test a temporary boot before selecting a kernel for daily use. The desktop installer does not install a kernel or put firmware on the device.

## Vela 1.1 test build

The Codex 0.177.4 Linux sandbox uses bubblewrap. The Vela kernel overlay now enables user, network, UTS, IPC and PID namespaces, seccomp filters and Landlock. The eight source patches were applied to [Cascadia c277add](https://github.com/rzxvx/Project-Cascadia/commit/c277add24f9b5e5606a116595e59d653fa18f8a0). The kernel was built from [Linux 6.12](https://github.com/torvalds/linux/commit/adc218676eef25575469234709c2d87185ca223a). The resolved configuration passed kernel/check.sh. The ARM ELF contained create_user_ns, sys_unshare, sys_seccomp, sys_landlock_create_ruleset and the iPadMiniMic and apple,internal-mic strings. The compiled device tree identifies apple,p105ap first.

The hashes below identify the local test build. The image has an empty CONFIG_INITRAMFS_SOURCE. This is a build check only. The desktop installer leaves the installed kernel, boot files and services in place. Confirm the actual board, boot method, recovery path, required initramfs and device-specific firmware before any separate kernel deployment. Run mini-check on the target before relying on workspace shell commands.

## Reproduce the source build

Use an existing trusted Cascadia cross-build environment with the ARM hard-float compiler, a full upstream Git checkout, dtc and a clone of Linux containing v6.12. Set CASCADIA and LINUX to these two checkouts. Export outside a Git worktree.

```bash
vela=$PWD
out=$(mktemp -d)/source
kernel/apply.sh "$CASCADIA" "$out"
cd "$out/devices/a5"
mkdir -p build/linux
git -C "$LINUX" archive adc218676eef25575469234709c2d87185ca223a | tar -xf - -C build/linux
dtc -q -I dts -O dtb -i dts dts/p105ap.dts -o build/p105ap.dtb
bash scripts/build-kernel.sh -j 4
"$vela/kernel/check.sh" build/out/kernel-config
```

The build used the Cascadia build container, gcc 11.4.0 and an empty CONFIG_INITRAMFS_SOURCE. The unmodified old configuration failed the Vela check because CONFIG_SECURITY was off. The updated configuration passed. The resulting ELF contains sys_landlock_create_ruleset and the P105 audio capture compatible string. The build's irq_rearm, pre_spawn, umt_go, aic1q34 and irq_try checks passed. The build reported 21 missing prototypes, one unused function and one unused variable. The ARM kernel image was 11,956,736 bytes. The device tree reported apple,p105ap as its first compatible string.

| Output | SHA-256 of the test build |
| --- | --- |
| zImage | `dbfc410e6f50e5f2062ffd466f8ccd9b7ee73e65f3aa364cb1b5b00d1f1a179d` |
| p105ap.dtb | `9871473a2912594fbfd3ce5a9f370e1ca9bf9b9270306930ed1bcabdbc0b489e` |

Compiler identity, paths and timestamps may change build hashes. This confirms a source build only. A device-specific initramfs, driver tests, Mesa build and actual boot validation are separate steps. Preserve a known working boot chain.
