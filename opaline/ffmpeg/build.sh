#!/usr/bin/env bash
set -euo pipefail
mode=$1
root=$(realpath -m "$2")
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$root"/{scratch,"$mode"}
export TMPDIR="$root/scratch"
cd "$root"
version=8.1.4
sha=8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac
archive=ffmpeg-$version.tar.xz
if [[ ! -f $archive ]]; then
  curl --proto '=https' --proto-redir '=https' -fLsS --retry 2 --max-time 240 \
    "https://ffmpeg.org/releases/$archive" -o "$archive.part"
  printf '%s  %s\n' "$sha" "$archive.part" | sha256sum --check -
  mv "$archive.part" "$archive"
fi
printf '%s  %s\n' "$sha" "$archive" | sha256sum --check -
[[ -f ffmpeg-$version/configure ]] || tar -xf "$archive"
cd "$mode"
case "$mode" in
  arm)
    test -d "$ARM_SYSROOT/usr/include"
    platform=(--enable-cross-compile --target-os=linux --arch=arm --cpu=cortex-a9
        --cc="$here/arm-cc" --as="$here/arm-cc" --ld="$here/arm-cc"
        --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib --strip=llvm-strip
        --enable-neon --disable-runtime-cpudetect --pkg-config=false)
    ;;
  host) platform=(--cc=clang --disable-x86asm) ;;
  *) echo "Use host or arm" >&2; exit 2 ;;
esac
# No FFmpeg protocols: the player owns URL validation, byte ranges, and TLS.
flags=(--disable-all --disable-autodetect --disable-network --disable-doc
       --disable-programs --disable-debug --disable-shared --enable-static
       --enable-pthreads --disable-w32threads --disable-os2threads
       --enable-small --enable-avutil --enable-avformat --enable-avcodec --enable-swresample
       --enable-demuxer=mov --enable-parser=h264,aac --enable-decoder=h264,aac
       --extra-cflags=-ffunction-sections --extra-cflags=-fdata-sections)
if [[ ! -f ffbuild/config.mak || "$here/build.sh" -nt ffbuild/config.mak || "$here/arm-cc" -nt ffbuild/config.mak ]] ||
   ! grep -q '^#define HAVE_PTHREADS 1$' config.h; then
   "../ffmpeg-$version/configure" "${platform[@]}" "${flags[@]}"
fi
grep -q '^#define CONFIG_GPL 0$' config.h
grep -q '^#define CONFIG_NONFREE 0$' config.h
grep -q '^#define HAVE_PTHREADS 1$' config.h
if [[ $mode == arm ]];then grep -q '^#define HAVE_NEON 1$' config.h;fi
make -j1 libavformat/libavformat.a libavcodec/libavcodec.a libswresample/libswresample.a libavutil/libavutil.a
