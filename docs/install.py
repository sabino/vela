#!/usr/bin/env python3
"""Vela installer for OpenSSH on Windows, macOS and Linux."""
import argparse
import hashlib
import pathlib
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

SHA = "ea764441634419ae528396252f05008c48e8d44f12aae32028ac5146466c0df8"
UPGRADE = "8f02bc5e17e95af1c708915bde640ebac2d2f651349f2b06e56960aeca33482c"
COMPACT = "545856cd9a1c5a9795a8e878eb111a1ef4b46a62ec95e611ace5f5709559ff8f"
URL = "https://github.com/sabino/vela/releases/download/v1.7.0/vela-armv7.tar.gz"
CHECK = r"""
set -eu
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Expected Cascadia on an iPad mini P105 running Alpine and labwc.' >&2; exit 1; }
"""
TRANSFER = r"""
umask 077
# On the P105 the verified input and output share a RAM filesystem.
# As the tar reader consumes an input segment, release its pages.
chunked=0
if [ "PROFILE" = "compact" ]; then
    minimum=265000
    if command -v split >/dev/null 2>&1; then
        chunked=1
        minimum=188416
    fi
    test "$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)" -gt "$minimum" ||
        { echo "Close apps before preparing the compact install." >&2; exit 1; }
fi
work=$(mktemp -d STAGE_DIR/vela-stage.XXXXXX)
scratch=0
cleanup(){
    cd /
    if [ "$scratch" = 1 ]; then
        umount "$work" && rmdir "$work"
    else
        rm -rf "$work"
    fi
}
trap cleanup EXIT
if [ "PROFILE" = "compact" ]; then
    if [ "$chunked" = 1 ];then
        mount -t tmpfs -o size=152m,mode=0700,nosuid,nodev tmpfs "$work"
    else
        mount -t tmpfs -o size=244m,mode=0700,nosuid,nodev tmpfs "$work"
    fi
    scratch=1
fi
cd "$work"
set -o pipefail
save_archive(){
    if [ "$chunked" = 1 ]; then
        LC_ALL=C split -b 2097152 - part-
    else
        cat > bundle
    fi
}
extract_verified(){
    if [ "$chunked" = 1 ]; then
        export LC_ALL=C
        set -- part-??
        test -f "$1"
        digest=$(cat "$@" | sha256sum)
        test "${digest%% *}" = "BUNDLE_SHA" ||
            { echo 'Checksum mismatch. Installation cancelled.' >&2; exit 1; }
        for part in "$@"; do
            cat "$part"
            rm "$part"
        done | tar -xzf -
    else
        echo "BUNDLE_SHA  bundle" | sha256sum -c -
        tar -xzf bundle
        rm bundle
    fi
}

save_archive
extract_verified
sh ./install
"""


def verify(path, expected=SHA):
    digest = hashlib.sha256()
    with path.open("rb") as fp:
        for part in iter(lambda: fp.read(131072), b""):
            digest.update(part)
    if digest.hexdigest() != expected:
        sys.exit("Checksum mismatch. Installation cancelled.")
    with tarfile.open(path) as tar:
        manifest = tar.extractfile("./SHA256SUMS")
        for line in manifest:
            sha, name = line.decode().strip().split(None, 1)
            member_hash = hashlib.sha256()
            with tar.extractfile("./" + name) as member:
                for chunk in iter(lambda: member.read(131072), b""):
                    member_hash.update(chunk)
            if member_hash.hexdigest() != sha:
                sys.exit("Invalid bundle member " + name)
    print("Verified Vela 1.7.0 and its file manifest.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", nargs="?", help="iPad address or OpenSSH alias")
    parser.add_argument("-i", "--identity", help="local SSH key file")
    parser.add_argument("-p", "--port", type=int)
    parser.add_argument("--archive", type=pathlib.Path, help="use a local release archive")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--upgrade", action="store_true", help="reuse the matching installed Codex CLI and stage in RAM")
    mode.add_argument("--compact", action="store_true", help="install Codex as a smaller read-only SquashFS image")
    parser.add_argument("--check", action="store_true", help="preflight without installing")
    parser.add_argument("--verify-only", action="store_true", help="verify the download without SSH")
    args = parser.parse_args()
    url = URL.replace("vela-armv7.tar.gz", "vela-upgrade-armv7.tar.gz") if args.upgrade else URL
    expected = UPGRADE if args.upgrade else SHA
    if args.compact:
        url = URL.replace("vela-armv7.tar.gz", "vela-compact-armv7.tar.gz")
        expected = COMPACT
    if not args.verify_only:
        if not args.host or not re.fullmatch(r"[A-Za-z0-9:][A-Za-z0-9._:%-]*", args.host):
            parser.error("Provide an iPad address or use --verify-only")
        ssh = ["ssh", "-T", "-o", "ConnectTimeout=90", "-o", "ForwardAgent=no",
               "-o", "ClearAllForwardings=yes", "-o", "PermitLocalCommand=no"]
        if args.identity:
            ssh += ["-i", str(pathlib.Path(args.identity).expanduser())]
        if args.port:
            ssh += ["-p", str(args.port)]
        ssh.append("root@" + args.host)
        subprocess.run(ssh + ["sh -c " + shlex.quote(CHECK)], check=True, stdin=subprocess.DEVNULL)
    with tempfile.TemporaryDirectory() as tmp:
        path = args.archive or pathlib.Path(tmp) / "vela-armv7.tar.gz"
        if not args.archive:
            with urllib.request.urlopen(url, timeout=60) as response, path.open("wb") as out:
                if not response.url.startswith("https://"):
                    sys.exit("HTTPS required")
                shutil.copyfileobj(response, out)
        verify(path, expected)
        if args.verify_only:
            return
        transfer = TRANSFER.replace("STAGE_DIR", "/tmp" if args.upgrade or args.compact else "/root")
        transfer = transfer.replace("PROFILE", "compact" if args.compact else "classic")
        script = CHECK + transfer.replace("BUNDLE_SHA", expected).rstrip()
        if args.check:
            script += " --check"
        with path.open("rb") as stream:
            subprocess.run(ssh + ["sh -c " + shlex.quote(script)], stdin=stream, check=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.CalledProcessError, tarfile.TarError) as error:
        sys.exit(str(error))
