#!/usr/bin/env python3
"""Add the two P105 media drivers to a fresh Vela kernel source export.

Read pinned Git objects from the Cascadia checkout. Never open a block
device, transfer a boot image, or put device firmware in the source tree.
"""
from pathlib import Path
import argparse
import subprocess

BASE = "c277add24f9b5e5606a116595e59d653fa18f8a0"
VXD = "ff7b64feab5d41aa00ef2bba85f468e7a64aa41c"  # Cascadia #108
M2 = "be15554ad6db26d8348151ed2a0fdca719227628"  # Cascadia #111
SOC = "devices/a5"
MEDIA = f"{SOC}/patches/files/drivers/media/platform/apple"
CONFIG = f"{SOC}/config/p105ap.config"
BOARD = f"{SOC}/dts/p105ap.dts"


def insert(text, needle, replacement):
    if text.count(needle) != 1:
        raise ValueError(f"Expected one Cascadia source anchor {needle!r}")
    return text.replace(needle, replacement)


def apply(repo, root):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=repo)

    def original(ref, name):
        return git("show", f"{ref}:{name}").decode()

    def revision(ref, exclusions):
        diff = git("diff", "--no-ext-diff", "--no-textconv", "--no-renames",
                   f"{BASE}...{ref}", "--", SOC)
        opts = ["--exclude=" + path for path in exclusions]
        subprocess.run(["git", "apply", *opts, "-"], cwd=root, input=diff, check=True)

    if (root / ".git").exists() or (root / SOC / "build").exists():
        raise ValueError("Use an unused source export outside the live checkout.")
    inside = subprocess.run(["git", "rev-parse", "--is-inside-work-tree"],
                            cwd=root, capture_output=True)
    if inside.returncode == 0:
        raise ValueError("Do not patch a Git working tree.")
    for ref in (BASE, VXD, M2):
        git("cat-file", "-e", ref + "^{commit}")
    for path in (CONFIG, BOARD, f"{MEDIA}/Kconfig", f"{MEDIA}/Makefile"):
        if not (root / path).is_file() or (root / path).is_symlink():
            raise ValueError("Incomplete export")
    if "CONFIG_PREEMPT=y" not in (root / CONFIG).read_text():
        raise ValueError("Apply Vela's series.sh to the export first.")
    revision(VXD, [CONFIG])
    revision(M2, [CONFIG, BOARD, f"{MEDIA}/Kconfig", f"{MEDIA}/Makefile"])
    for leaf in ("Kconfig", "Makefile"):
        name = f"{MEDIA}/{leaf}"
        old, new = original(BASE, name), original(M2, name)
        if not new.startswith(old):
            raise ValueError("Unexpected M2 build definition")
        with (root / name).open("a") as dest:
            dest.write(new[len(old):])

    # Both proposals introduce the same parent. Add just the scaler gate
    # and its device to the tree already containing the decoder.
    source = original(M2, BOARD)
    board = (root / BOARD).read_text()
    parent = source[source.index("        hperf_nrt_ps:"):source.index("        scaler0_ps:")]
    if board.count(parent) != 1:
        raise ValueError("The VXD and scaler clock definitions disagree")
    for start, anchor in (("        scaler0_ps:", "        /* The speakers' power states:"),
                          ("        /* Apple A5 M2Scaler", "        i2c0: i2c@3200000")):
        addition = source[source.index(start):source.index(anchor, source.index(start))]
        board = insert(board, anchor, addition + anchor)
    (root / BOARD).write_text(board)
    with (root / CONFIG).open("a") as f:
        f.write("\nCONFIG_VIDEO_APPLE_VXD=y\n\nCONFIG_VIDEO_APPLE_M2SCALER=y\n")
        f.write("CONFIG_CMA_SIZE_MBYTES=96\n")

    # Cascadia copies an explicit list of driver files into the Linux tree.
    script = root / SOC / "scripts/apply-kernel-patches.py"
    files = sorted([*(root / MEDIA).glob("apple-m2scaler*"),
                    *(root / MEDIA / "vxd").iterdir()])
    if len(files) != 23 or any(not x.is_file() or x.is_symlink() for x in files):
        raise ValueError("Unexpected set of VXD and M2 files")
    extra = "".join(f'\n    "{p.relative_to(root / SOC / "patches/files")}",'
                    for p in files)
    anchor = '    "drivers/media/platform/apple/apple-h4isp.c",'
    script.write_text(insert(script.read_text(), anchor, anchor + extra))

    stage2 = root / SOC / "initramfs/sbin/p105-stage2"
    anchor = "--subsystem-match=power_supply "
    stage2.write_text(insert(stage2.read_text(), anchor, anchor +
                             "--subsystem-match=video4linux --subsystem-match=media "
                             "--subsystem-match=iio "))
    print("Prepared P105 VXD and M2Scaler sources with one parent clock and media coldplug.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("export", type=Path)
    opts = parser.parse_args()
    apply(opts.checkout.resolve(strict=True), opts.export.resolve(strict=True))
