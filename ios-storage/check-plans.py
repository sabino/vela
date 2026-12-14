#!/usr/bin/env python3
"""Exercise the picker handoff offline. Requires an owner's private inputs."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("inputs", type=Path, help="Verified pre-growth survey as for prepare-growth.py")
    ap.add_argument("--cascadia", required=True, type=Path)
    ap.add_argument("--audit-map", type=Path, required=True)
    args = ap.parse_args()
    os.umask(0o077)
    sys.dont_write_bytecode = True
    module_dir = args.cascadia.resolve(strict=True) / "devices/a5/tools/nand-volume"
    sys.path.insert(0, str(module_dir))
    import lwvm
    spec = importlib.util.spec_from_file_location("growth", Path(__file__).with_name("prepare-growth.py"))
    growth = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(growth)
    audit = args.audit_map.resolve(strict=True)

    def check(ok, message):
        if not ok:
            raise RuntimeError(message)

    def rejected(folder, label):
        try:
            growth.plan(folder, lwvm)
        except (KeyError, TypeError, ValueError, lwvm.LwvmError):
            return
        raise RuntimeError("Unexpected acceptance of " + label)

    with tempfile.TemporaryDirectory(prefix="cascadia-check-") as scratch:
        d = Path(scratch)
        for file in ["primary.bin", "secondary.bin", "hfs.txt", "org.cascadia.storage-request.json"]:
            shutil.copyfile(args.inputs / file, d / file)
        request = d / "org.cascadia.storage-request.json"
        first = request.read_bytes()
        chosen = json.loads(first)
        old, new, report = growth.plan(d, lwvm)
        current = report["currentMiB"]
        target = report["targetMiB"]
        proposed = d / "proposed.bin"
        proposed.write_bytes(new)
        subprocess.run([audit, d / "primary.bin", proposed], check=True)
        for a, b in [(new, old), (old, old), (old, new[:-1]),
                     (old, bytes([new[0] ^ 1]) + new[1:])]:
            (d / "test-a").write_bytes(a)
            (d / "test-b").write_bytes(b)
            p = subprocess.run([audit, d / "test-a", d / "test-b"], stderr=subprocess.PIPE)
            check(p.returncode == 1, "Bad pair accepted or audit process failed")
        print("PASS audit rejected reversed, unchanged, short and damaged plans")
        for key, value in [
            ("targetMiB", current), ("targetMiB", current + 1), ("targetMiB", current - 256),
            ("targetMiB", True), ("targetMiB", str(target)), ("schema", True),
            ("currentMiB", current - 256), ("dataBlocks", report["beforeDataBlocks"] - 1),
            ("model", "other"), ("build", "other")
        ]:
            request.write_text(json.dumps({**chosen, key: value}))
            rejected(d, key)
        for invalid in (b'[]', b'null', b'{}', b' '*4096,
                        b'{"targetMiB":0,' + json.dumps(chosen).encode()[1:]):
            request.write_bytes(invalid)
            rejected(d, "malformed request")
        request.write_bytes(first)
        (d / "secondary.bin").write_bytes(new)
        rejected(d, "mismatched headers")
        (d / "secondary.bin").write_bytes(old)
        print("PASS rejected stale and malformed requests and mismatched map copies")

        def hfs(total, free):
            (d / "hfs.txt").write_text(
                "signature=HX\nversion=5\nattributes=0x2000\nblocksize=4096\n"
                f"total={total}\nfree={free}\nalt_signature=HX\nalt_total={total}\n")
        required = (target - current) * 256 + 262144
        hfs(report["beforeDataBlocks"], required - 1)
        rejected(d, "too little free space")
        hfs(report["beforeDataBlocks"], required)
        _, at_limit, _ = growth.plan(d, lwvm)
        check(at_limit == new, "The exact margin changed the plan")
        print("PASS one-block margin boundary")
        if target - current >= 512:
            middle = current + 256
            request.write_text(json.dumps({**chosen, "targetMiB": middle}))
            _, half, status = growth.plan(d, lwvm)
            (d / "primary.bin").write_bytes(half)
            (d / "secondary.bin").write_bytes(half)
            hfs(status["targetDataBlocks"], required - 65536)
            request.write_bytes(first)
            rejected(d, "stale selection after a previous grow")
            request.write_text(json.dumps({**chosen, "currentMiB": middle,
                                           "dataBlocks": status["targetDataBlocks"]}))
            _, final, _ = growth.plan(d, lwvm)
            proposed.write_bytes(final)
            subprocess.run([audit, d / "primary.bin", proposed], check=True)
            print("PASS recalculated from the intermediate map")
    print("PASS all checks used private copies")


if __name__ == "__main__":
    main()
