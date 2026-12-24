#!/usr/bin/env python3
"""Export every campaign map to one compact format with a shared block list.
Usage: export_maps.py <Mindustry checkout> <output dir>
"""
import struct, sys, zlib
from pathlib import Path
import msav

repo, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
palette, total, failed, sizes = {}, 0, [], []
paths = sorted((repo / "core/assets/maps").rglob("*.msav"))
paths = [p for p in paths if p.parent.name != "default"]
for path in paths:
    try:
        w, h, floor, ore, block = msav.read(path)
    except Exception as e:
        failed.append((path.stem, repr(e)))
        continue
    body = b""
    for layer in (floor, ore, block):
        body += struct.pack(f"<{w*h}H", *(palette.setdefault(n, len(palette)) for n in layer))
    data = struct.pack("<HH", w, h) + zlib.compress(body, 9)
    (out / f"{path.parent.name}-{path.stem}.map").write_bytes(data)
    total += len(data)
    sizes.append((w, h))
(out / "blocks.txt").write_text("\n".join(palette) + "\n")
print(f"{len(sizes)} maps exported, {len(failed)} failed {failed[:3]}")
print(f"{total / 1e6:.1f} MB compressed, {len(palette)} block names, largest side {max(max(s) for s in sizes)}")
