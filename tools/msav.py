"""Reader for Mindustry map files (.msav), GPL-3.0. Formats taken from SaveVersion.java."""
import re
import io, struct, zlib

class _R:
    def __init__(s, b): s.f = io.BytesIO(b)
    def u(s, fmt): return struct.unpack(">" + fmt, s.f.read(struct.calcsize(fmt)))[0]
    def utf(s): return s.f.read(s.u("H")).decode()
    def chunk(s): return _R(s.f.read(s.u("i")))

def area(meta):
    """Erekir maps are played in a part of their ground only: (x, y, width, height), or None."""
    if b"planet:erekir" not in meta or b"limitMapArea:true" not in meta: return None
    found = [re.search(k + rb":(\d+)", meta) for k in (b"limitX", b"limitY", b"limitWidth", b"limitHeight")]
    return tuple(int(m.group(1)) if m else 0 for m in found)          # a zero side is left out of the file

def cropped(crop, w, h, block):
    x0, y0, cw, ch = crop
    x1, y1 = x0 + cw, y0 + ch
    for i, b in enumerate(block):
        if b.startswith("core"):
            x, y = i % w, i // w
            x0, y0, x1, y1 = min(x0, x - 14), min(y0, y - 14), max(x1, x + 15), max(y1, y + 15)
    x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, w), min(y1, h)
    return x0, y0, x1 - x0, y1 - y0

def offset(path):
    """Where the played part starts in the whole map."""
    return read(path, at=True)

# Sectors whose map grows while they are played: the widest area they reach, None for all of the map.
FINAL = {"onset": (224, 67, 119, 293), "aegis": (0, 0, 400, 400), "basin": None, "marsh": None,
         "peaks": None, "stronghold": None, "siege": None}

def read(path, teams=None, raws=None, at=False, first=None):
    """Returns width, height and three lists of block names (floor, ore, block), y pointing up."""
    r = _R(zlib.decompress(path.read_bytes()))
    assert r.f.read(4) == b"MSAV"
    version = r.u("i")
    meta = r.chunk()
    meta = meta.f.read()
    crop = area(meta)
    if first is not None and b"limitMapArea:true" in meta:      # the area a sector opens with
        found = [re.search(k + rb":(\d+)", meta) for k in (b"limitX", b"limitY", b"limitWidth", b"limitHeight")]
        first.extend(int(m.group(1)) if m else 0 for m in found)
    if version >= 12: r.chunk()                 # patches come before the content list
    content = r.chunk()
    if version == 11: r.chunk()                 # ...but after it in version 11
    blocks = []
    for _ in range(content.u("B")):
        kind, total = content.u("b"), content.u("h")
        names = [content.utf() for _ in range(total)]
        if kind == 1: blocks = names
    m = r.chunk()
    w, h = m.u("H"), m.u("H")
    n = w * h
    floor, ore, block = [""] * n, [""] * n, ["air"] * n
    i = 0
    while i < n:
        f, o, run = m.u("h"), m.u("h"), m.u("B")
        for j in range(i, i + run + 1): floor[j], ore[j] = blocks[f], blocks[o]
        i += run + 1
    short = version < 10                        # ShortChunkSaveVersion: 2-byte building sizes
    i = 0
    while i < n:
        b, flags = blocks[m.u("h")], m.u("B")
        entity, data, center = flags & 1, flags & 4, True
        old_data = short and flags & 2
        if data: m.f.read(7)
        if entity: center = m.u("?")
        if center: block[i] = b
        if entity:
            if center:
                raw = m.f.read(m.u("H" if short else "i"))
                if teams is not None: teams[i] = raw[6]     # revision, health (4), rotation, team
                if raws is not None: raws[i] = raw
        elif old_data:
            m.f.read(1)
            block[i] = b
        elif not data:
            run = m.u("B")
            for j in range(i + 1, i + run + 1): block[j] = b
            i += run
        i += 1
    assert m.f.read() == b"", "map region not fully read"
    if crop:                                    # the first area, widened to take in every base
        crop = cropped(crop, w, h, block)
        if path.stem in FINAL:
            crop = FINAL[path.stem] and cropped(FINAL[path.stem], w, h, block)
        if at: return crop[:2] if crop else (0, 0)
    if crop:                                    # keep the part of the map that is played
        x0, y0, cw, ch = crop
        keep = [(y0 + y) * w + x0 + x for y in range(ch) for x in range(cw)]
        for extra in (teams, raws):
            if extra is None: continue
            moved = {j: extra[i] for j, i in enumerate(keep) if i in extra}
            extra.clear(); extra.update(moved)
        floor, ore, block = ([layer[i] for i in keep] for layer in (floor, ore, block))
        return cw, ch, floor, ore, block
    return (0, 0) if at else (w, h, floor, ore, block)

def map_of(repo, root, name):
    """Where the map of a sector is: named ones, hand-made numbered ones, or generated ones."""
    if name in ("onset", "aegis", "lake", "intersect", "atlas", "basin", "marsh", "peaks", "caldera-erekir", "stronghold", "siege", "crossroads", "ravine", "crevice", "karst", "origin", "split"): return repo / f"core/assets/maps/erekir/{name}.msav"
    if not name.startswith("sector-"): return repo / f"core/assets/maps/serpulo/{name}.msav"
    hidden = repo / f"core/assets/maps/serpulo/hidden/{name[7:]}.msav"
    return hidden if hidden.exists() else root / f"data/sectors/{name}.msav"
