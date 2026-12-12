# P105 build verification

On 12 December 2026 the optional overlay was rebuilt from [Cascadia c277add](https://github.com/rzxvx/Project-Cascadia/commit/c277add24f9b5e5606a116595e59d653fa18f8a0) and upstream [Linux 6.12](https://github.com/torvalds/linux/commit/adc218676eef25575469234709c2d87185ca223a). The desktop archive is separate. No initramfs, device firmware or calibration data is distributed by this build.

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
bash scripts/build-kernel.sh -j 7
"$vela/kernel/check.sh" build/out/kernel-config
```

The build used the Cascadia build container, gcc 11.4.0 and an empty CONFIG_INITRAMFS_SOURCE. The unmodified old configuration failed the Vela check because CONFIG_SECURITY was off. The updated configuration passed. The resulting ELF contains sys_landlock_create_ruleset and the P105 audio capture compatible string. The build's irq_rearm, pre_spawn, umt_go, aic1q34 and irq_try checks passed. Twenty upstream compiler warnings were recorded, consisting of missing prototypes and unused definitions. The ARM kernel image was 11,932,160 bytes. The device tree reported apple,p105ap as its first compatible string.

| Output | SHA-256 of the test build |
| --- | --- |
| zImage | `52f3eb1941538d546716ac2d253653a06a46441ba2cdf5739246832e4fc9b268` |
| p105ap.dtb | `9871473a2912594fbfd3ce5a9f370e1ca9bf9b9270306930ed1bcabdbc0b489e` |

Compiler identity, paths and timestamps may change build hashes. This confirms a source build only. A device-specific initramfs, driver tests, Mesa build and actual boot validation are separate steps. Preserve a known working boot chain.
