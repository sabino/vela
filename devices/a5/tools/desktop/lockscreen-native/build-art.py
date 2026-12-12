#!/usr/bin/env python3
"""Bake the static Cairo artwork. Capacity, clock, and motion are drawn on-device."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from procedural_charging import _Artwork

out = Path(sys.argv[1])
for width, height in ((1024, 768), (768, 1024)):
    for charging in (False, True):
        for full in (False, True):
            plate = _Artwork(width, height, 0, charging,
                             cell_level=100 if full else 0).plate
            plate.flush()
            (out / f"{width}x{height}-{int(charging)}-{int(full)}.rgb").write_bytes(
                plate.get_data()
            )
