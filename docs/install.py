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

SHA = "ede691a9be3a0490fc03736e781c2d9a6f8e5aabe7f86fdf8a23582a2a5787b5"
UPGRADE = "9a3f6562eba5e713ff545d1bbeed65765df08d8ed3a6fa2c1bb22cff9a77e537"
COMPACT = "99cba688b5aeecafc0a0862eacead7ea3dbdd1e1e940e565ce41d92aadbae766"
URL = "https://github.com/sabino/vela/releases/download/v1.4.1/vela-armv7.tar.gz"
CHECK = r"""
set -eu
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Expected Cascadia on an iPad mini P105 running Alpine and labwc.' >&2; exit 1; }
"""
TRANSFER = r"""
umask 077
if [ "PROFILE" = "compact" ]; then
    test "$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)" -gt 265000 ||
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
# P105 /tmp is normally 128 MiB. The verified archive and extracted
# image briefly coexist. A private, capped tmpfs avoids staging in NAND.
if [ "PROFILE" = "compact" ]; then
    mount -t tmpfs -o size=236m,mode=0700,nosuid,nodev tmpfs "$work"
    scratch=1
fi
cd "$work"
cat > bundle
echo 'BUNDLE_SHA  bundle' | sha256sum -c -
tar -xzf bundle
rm bundle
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
    print("Verified Vela 1.4.1 and its file manifest.", flush=True)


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
