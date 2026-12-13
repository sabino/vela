#!/bin/bash
# Run with an empty build directory and an Alpine armv7 sysroot.
set -euo pipefail
here=$(cd "$(dirname "$0")"; pwd)
out=$(realpath -m "${OUT:-$here/../../../../build/mini}")
work=$(realpath -m "${1:?give a build directory}")
sys=$(realpath "${2:?give the Alpine sysroot}")
pc="$sys/usr/lib/pkgconfig"
[ -f "$pc/libcap.pc" ] || pc=$sys/usr/libpkgconfig
for f in "$pc/libcap.pc" "$sys"/usr/lib/{libcrypto,libssl,libcap,liblzma,libbz2,libatomic,libz}.a; do test -s "$f"; done
mkdir -p "$out/arm" "$out/licenses" "$work"
case "$(stat -f -c %T "$work")" in
  tmpfs|ramfs) echo 'Choose a disk-backed build directory. Compiling the CLI needs several GiB.' >&2; exit 2 ;;
esac
cd "$work"
mkdir src seccompiler pagable tmp bin
curl -fsSL --retry 2 https://codeload.github.com/openai/codex/tar.gz/refs/tags/rust-v0.177.4 -o codex.tar.gz
curl -fsSL --retry 2 https://static.crates.io/crates/seccompiler/seccompiler-0.5.0.crate -o seccompiler.crate
curl -fsSL --retry 2 https://static.crates.io/crates/pagable/pagable-0.4.1.crate -o pagable.crate
sha256sum -c <<'SUM'
d1e67f0f56911a1760bb3364e0e9b290cde570f2381974200a58d15c41656549  codex.tar.gz
a4ae55de56877481d112a559bbc12667635fdaf5e005712fd4e2b2fa50ffc884  seccompiler.crate
3658968938a4d1eaa1987e69dcd84b01fb067c5b3416dccc8d71373b6ded6821  pagable.crate
SUM
tar xzf codex.tar.gz --strip-components=1 -C src
tar xzf seccompiler.crate --strip-components=1 -C seccompiler
tar xzf pagable.crate --strip-components=1 -C pagable
patch --batch -p1 <"$here/armv7.patch"
printf 'paths = ["%s/seccompiler", "%s/pagable"]\n' "$work" "$work" >arm-config.toml
cat > bin/arm-cc <<'WRAP'
#!/bin/sh
exec clang --target=armv7-alpine-linux-musleabihf -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard --sysroot="$ARM_SYSROOT" -B"$ARM_GCC" -L"$ARM_GCC" -fuse-ld=lld -Qunused-arguments "$@"
WRAP
chmod +x bin/arm-cc
export ARM_SYSROOT="$sys" ARM_GCC
ARM_GCC=$(dirname "$(find "$sys/usr" -name libgcc.a -print -quit)")
test -f "$ARM_GCC/libgcc.a"
export RUSTUP_TOOLCHAIN=1.98.0 CARGO_TARGET_DIR="$work/target" TMPDIR="$work/tmp" CARGO_BUILD_JOBS="${JOBS:-${CARGO_BUILD_JOBS:-1}}" RAYON_NUM_THREADS="${RAYON_NUM_THREADS:-1}"
export CARGO_PROFILE_RELEASE_LTO=off CARGO_PROFILE_RELEASE_CODEGEN_UNITS=16 CARGO_PROFILE_RELEASE_OPT_LEVEL=s CARGO_PROFILE_RELEASE_DEBUG=0 CARGO_INCREMENTAL=0
target=armv7-unknown-linux-musleabihf
export CARGO_TARGET_ARMV7_UNKNOWN_LINUX_MUSLEABIHF_LINKER=rust-lld
export CC_armv7_unknown_linux_musleabihf="$work/bin/arm-cc" AR_armv7_unknown_linux_musleabihf=llvm-ar
export ARMV7_UNKNOWN_LINUX_MUSLEABIHF_OPENSSL_DIR="$sys/usr" ARMV7_UNKNOWN_LINUX_MUSLEABIHF_OPENSSL_NO_VENDOR=1 ARMV7_UNKNOWN_LINUX_MUSLEABIHF_OPENSSL_STATIC=1
export TARGET_PKG_CONFIG_SYSROOT_DIR="$sys" TARGET_PKG_CONFIG_LIBDIR="$pc" TARGET_PKG_CONFIG_ALLOW_CROSS=1 LIBCAP_STATIC=1
(cd src/codex-rs; nice -n 12 cargo build --config 'profile.release.package.codex-core.codegen-units=128' --config ../../arm-config.toml --release --target "$target" --bin codex -p codex-cli)
cp src/{LICENSE,NOTICE} seccompiler/LICENSE-* "$out/licenses/"
cp src/codex-rs/vendor/bubblewrap/COPYING "$out/licenses/BUBBLEWRAP-COPYING"
llvm-strip -o "$out/arm/codex" "target/$target/release/codex"
chmod 755 "$out/arm/codex"
qemu-arm-static -cpu cortex-a9 "$out/arm/codex" --version
