"""Verify both compact installer paths and the desktop-only RAM budget."""
from pathlib import Path
import re
import sys
import tarfile

MIB = 1024 * 1024


def pages(n):
    return ((n + 4095) // 4096) * 4096


def envelopes(archive, chunk):
    size = archive.stat().st_size
    peak = pages(size)
    written = 0
    with archive.open("rb") as stream, tarfile.open(fileobj=stream, mode="r|gz") as bundle:
        for entry in bundle:
            if not entry.isdir() and not entry.isfile():
                raise ValueError(f"Non-file entry in {archive.name}")
            if entry.isdir():
                written += 4096
                continue
            member = bundle.extractfile(entry)
            while True:
                data = member.read(256 * 1024)
                if not data:
                    break
                written += pages(len(data))
                # Allow one complete segment for read-ahead and pipe buffers.
                freed = max(0, stream.tell() // chunk - 1) * chunk
                peak = max(peak, pages(size - freed) + written)
    return peak, pages(size) + written


def check_installers(root, installers):
    settings = []
    for installer in installers:
        text = installer.read_text()
        limits = re.findall(r"size=(\d+)m,mode=0700,nosuid,nodev", text)
        segment = re.findall(r"split -b (\d+) - part-", text)
        if len(limits) != 2 or len(segment) != 1:
            raise ValueError(f"Missing installer settings in {installer}")
        settings.append(tuple(map(int, limits + segment)))
    if not settings or len(set(settings)) != 1:
        raise ValueError("Inconsistent compact staging limits")
    small, fallback, chunk = settings[0]
    if chunk < MIB or chunk % 4096:
        raise ValueError("Expected page-aligned segments of at least one MiB")
    compact, whole = envelopes(root / "vela-compact-armv7.tar.gz", chunk)
    _, upgrade = envelopes(root / "vela-upgrade-armv7.tar.gz", chunk)
    for name, peak, limit in (("compact", compact, small),
                              ("fallback", whole, fallback),
                              ("upgrade", upgrade, 64)):
        print(f"{name} estimated peak {peak / MIB:.2f} MiB under {limit} MiB")
        if peak + 4 * MIB > limit * MIB:
            raise ValueError(f"Insufficient space for {name} with 4 MiB headroom")


if __name__ == "__main__":
    check_installers(Path(sys.argv[1]), [Path(name) for name in sys.argv[2:]])
