"""Reader for Mindustry map files (.msav), GPL-3.0. Formats taken from SaveVersion.java."""
import io, struct, zlib

class _R:
    def __init__(s, b): s.f = io.BytesIO(b)
    def u(s, fmt): return struct.unpack(">" + fmt, s.f.read(struct.calcsize(fmt)))[0]
    def utf(s): return s.f.read(s.u("H")).decode()
    def chunk(s): return _R(s.f.read(s.u("i")))

def read(path, teams=None, raws=None):
    """Returns width, height and three lists of block names (floor, ore, block), y pointing up."""
    r = _R(zlib.decompress(path.read_bytes()))
    assert r.f.read(4) == b"MSAV"
    version = r.u("i")
    r.chunk()                                   # meta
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
    return w, h, floor, ore, block

def map_of(repo, root, name):
    """Where the map of a sector is: named ones, hand-made numbered ones, or generated ones."""
    if not name.startswith("sector-"): return repo / f"core/assets/maps/serpulo/{name}.msav"
    hidden = repo / f"core/assets/maps/serpulo/hidden/{name[7:]}.msav"
    return hidden if hidden.exists() else root / f"data/sectors/{name}.msav"
