# P105 build verification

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
