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

SHA = "0e3b799e1482c1d103e15045082be1aad51bd0c16b087b3151186d1b979d756a"
URL = "https://github.com/sabino/vela/releases/download/v1.1.0/vela-armv7.tar.gz"
CHECK = r"""
set -eu
test "$(id -u)" = 0 && test -f /etc/alpine-release &&
test "$(uname -m)" = armv7l && test -f /etc/xdg/labwc/autostart &&
tr '\000' '\n' < /proc/device-tree/compatible | grep -qx 'apple,p105ap' ||
    { echo 'Expected Cascadia on an iPad mini P105 running Alpine and labwc.' >&2; exit 1; }
"""
TRANSFER = r"""
umask 077
work=$(mktemp -d /root/vela-stage.XXXXXX)
trap 'rm -rf "$work"' EXIT
cd "$work"
cat > bundle
echo '0e3b799e1482c1d103e15045082be1aad51bd0c16b087b3151186d1b979d756a  bundle' | sha256sum -c -
tar -xzf bundle
sh ./install
"""


def verify(path):
    digest = hashlib.sha256()
    with path.open("rb") as fp:
        for part in iter(lambda: fp.read(131072), b""):
            digest.update(part)
    if digest.hexdigest() != SHA:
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
    print("Verified Vela 1.1.0 and its file manifest.", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", nargs="?", help="iPad address or OpenSSH alias")
    parser.add_argument("-i", "--identity", help="local SSH key file")
    parser.add_argument("-p", "--port", type=int)
    parser.add_argument("--archive", type=pathlib.Path, help="use a local release archive")
    parser.add_argument("--check", action="store_true", help="preflight without installing")
    parser.add_argument("--verify-only", action="store_true", help="verify the download without SSH")
    args = parser.parse_args()
    if not args.verify_only:
        if not args.host or not re.fullmatch(r"[A-Za-z0-9:][A-Za-z0-9._:%-]*", args.host):
            parser.error("Provide an iPad address or use --verify-only")
        ssh = ["ssh", "-T", "-o", "ConnectTimeout=12", "-o", "ForwardAgent=no",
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
            with urllib.request.urlopen(URL, timeout=60) as response, path.open("wb") as out:
                if not response.url.startswith("https://"):
                    sys.exit("HTTPS required")
                shutil.copyfileobj(response, out)
        verify(path)
        if args.verify_only:
            return
        script = CHECK + TRANSFER.rstrip() + (" --check" if args.check else "")
        with path.open("rb") as stream:
            subprocess.run(ssh + ["sh -c " + shlex.quote(script)], stdin=stream, check=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.CalledProcessError, tarfile.TarError) as error:
        sys.exit(str(error))
