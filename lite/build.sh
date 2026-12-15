#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build Web Lite in a private work tree. Install nothing into the build host.
set -euo pipefail
base=$(cd "$(dirname "$0")" && pwd)
out=$(realpath -m "${1:?Usage: lite/build.sh OUTPUT [netsurf-all-3.11.tar.gz]}")
mkdir -p "$out"
archive=${2:-"$out/netsurf-all-3.11.tar.gz"}
file=netsurf-all-3.11.tar.gz
if ! test -f "$archive"; then
    test "$#" -lt 2
    curl --fail --location --proto '=https' --proto-redir '=https' --retry 2 \
        "https://distfiles.alpinelinux.org/distfiles/v3.24/$file" -o "$archive"
fi
digest=f931687e08976ca336762587cc1ac75e45518be62b19d1d31aac3063b92b9666f8a022ff3a183e80c89404ba8ff33458b26521130e96943043085a42291ee283
printf '%s  %s\n' "$digest" "$archive" | sha512sum -c -
work=$(mktemp -d "$out/net-build.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
tar --no-same-owner --no-same-permissions -C "$work" -xzf "$archive"
cd "$work/netsurf-all-3.11"
python3 "$base/prepare.py" "$PWD"
cp "$base/Makefile.config" netsurf/
export TARGET=gtk3
export BUILD="${BUILD:-$(cc -dumpmachine)}"
export HOST="${HOST:-$BUILD}"
export NSSHARED="$PWD/buildsystem"
prefix="$PWD/inst-gtk3"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export PATH="$prefix/bin:$PATH"
mkdir -p "$prefix/bin" "$prefix/lib" "$prefix/include"
export CFLAGS="${CFLAGS:-} -fcommon"
pkg-config --exists gtk+-3.0 gdk-wayland-3.0 fontconfig libcurl openssl expat libwebp libpng wayland-client
libs=(libnslog libwapcaplet libparserutils libcss libhubbub libdom libnsbmp libnsgif libnsutils libutf8proc libnspsl libsvgtiny)
for lib in buildsystem "${libs[@]}"; do
    # The HTML entity tree otherwise depends on Perl's randomized key order.
    # Scope the seed to this one build tool. The browser gets no such setting.
    tool=()
    if [[ "$lib" = libhubbub ]]; then
        tool=(env PERL_HASH_SEED=0 PERL_PERTURB_KEYS=0)
    fi
    "${tool[@]}" make -C "$lib" -j1 install BUILD="$BUILD" HOST="$HOST" PREFIX="$prefix" \
        WARNFLAGS='-Wall -W -Wno-error' Q=@ DESTDIR=
done
compiler=${LITE_CC:-cc}
stripper=${STRIP:-strip}
make -C netsurf -j1 HOST=Linux TARGET=gtk3 PREFIX=/usr/local CC="$compiler" STRIP="$stripper"
"$stripper" --strip-unneeded netsurf/nsgtk3 -o "$work/vela-lite"
# LLD hashes the debug sections before strip, including the temporary
# extraction path. Identify the distributed file by its final SHA-256.
"$stripper" --remove-section=.note.gnu.build-id "$work/vela-lite" -o "$work/reader"
python3 "$base/resources.py" "$out/lite"
for lib in netsurf "${libs[@]}"; do
    license=$lib/COPYING
    if [[ $lib = libutf8proc ]]; then license=$lib/LICENSE.md; fi
    test -s "$license"
    printf '\n%s\n\n' "$lib"
    cat "$license"
done > "$out/lite/COPYING"
install -m 755 "$work/reader" "$out/vela-lite"
file "$out/vela-lite"
wc -c "$out/vela-lite"
sha256sum "$out/vela-lite"
