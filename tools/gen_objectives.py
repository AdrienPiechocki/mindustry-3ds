#!/usr/bin/env python3
"""Write source/objectives_gen.h from the objectives of each sector's map and the game's bundles.
Usage: gen_objectives.py <Mindustry checkout> <project dir>
The first two sectors are left out: the port's tutorial covers them.
"""
import io, json, re, struct, sys, textwrap, zlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import msav

repo, root = Path(sys.argv[1]), Path(sys.argv[2])
names = (root / "tools/sectors.txt").read_text().split()
def listed(variable):
    text = (root / "tools/gen_blocks.py").read_text()
    return re.findall(r'"([\w-]+)"', re.search(variable + r" = \[(.*?)\]", text, re.S).group(1))
BLOCKS, UNITS, ITEMS = listed("NAMES"), listed("UNIT_NAMES"), listed("ITEMS")

def parse(s, i):
    """The game's relaxed JSON: unquoted keys and words."""
    while s[i] in " \n\t": i += 1
    if s[i] in "{[":
        close, out, i = "}" if s[i] == "{" else "]", {} if s[i] == "{" else [], i + 1
        while True:
            while s[i] in ", \n\t": i += 1
            if s[i] == close: return out, i + 1
            if close == "}":
                j = s.index(":", i)
                key = s[i:j].strip().strip('"')
                out[key], i = parse(s, j + 1)
            else:
                value, i = parse(s, i)
                out.append(value)
    if s[i] == '"':
        j = i + 1
        while s[j] != '"': j += 2 if s[j] == "\\" else 1
        return s[i + 1:j], j + 1
    j = i
    while s[j] not in ",}]": j += 1
    return s[i:j].strip(), j

def bundle(file):
    found = {}
    lines = iter((repo / "core/assets/bundles" / file).read_text().splitlines())
    for line in lines:
        while line.endswith("\\"): line = line[:-1] + next(lines, "")
        if "=" in line and not line.startswith("#"):
            key, value = line.split("=", 1)
            found[key.strip()] = value.strip()
    return found
words = [bundle("bundle.properties"), bundle("bundle_fr.properties")]

def clean(s, lang):
    s = s.replace("\\n", "\n").replace("’", "'").replace("…", "...").replace("œ", "oe")
    s = re.sub(r":([a-z-]+):", lambda m: "", s)
    s = re.sub(r"\[[^\]\n]*\]", "", s)
    s = "".join(c for c in s if c == "\n" or " " <= c <= "ÿ")
    s = re.sub(r"  +", " ", s)
    out = [l for part in s.split("\n") if part.strip() for l in textwrap.wrap(part, 58)]
    return "\n".join(out[:4])

def text(key, lang):
    if not key.startswith("@"): return clean(key, lang)
    k = key[1:]
    return clean(words[lang].get(k + ".mobile") or words[lang].get(k) or words[0].get(k + ".mobile") or words[0].get(k, ""), lang)

def rules_of(name):
    f = io.BytesIO(zlib.decompress(msav.map_of(repo, root, name).read_bytes()))
    u = lambda s: struct.unpack(">" + s, f.read(struct.calcsize(s)))[0]
    f.read(4); u("i"); u("i")
    meta = {}
    for _ in range(u("h")):
        k = f.read(u("H")).decode()
        meta[k] = f.read(u("H")).decode("utf-8", "replace")
    return meta["rules"]

KINDS = ["Timer", "BuildCount", "UnitCount", "CoreItem", "Item", "Produce", "DestroyBlock", "DestroyBlocks", "CommandMode"]
tables, sectors = [], {}
for number, name in enumerate(names):
    if name in ("groundZero", "frozenForest"): continue
    rules = rules_of(name)
    start = rules.find("objectives:[")
    if start < 0: continue
    listed_ = parse(rules, start + len("objectives:"))[0]
    if not listed_: continue
    height = msav.read(msav.map_of(repo, root, name))[1]
    entries = []
    for o in listed_[:32]:
        kind, what, count, x, y = o["class"], 0, 1, 0, 0
        if kind == "BuildCount":
            what = BLOCKS.index(o["block"]) if o.get("block") in BLOCKS else -1
        elif kind == "UnitCount":
            what = UNITS.index(o.get("unit", "dagger")) if o.get("unit", "dagger") in UNITS else -1
        elif kind in ("CoreItem", "Item", "Produce"):
            item = o.get("item") or o.get("content") or "copper"
            what = ITEMS.index(item) + 1 if item in ITEMS else -1
        elif kind in ("DestroyBlock", "DestroyBlocks"):
            spot = o.get("pos") or (o.get("positions") or [{}])[-1]
            left, low = msav.offset(msav.map_of(repo, root, name))
            x, y = int(spot.get("x", 0)) - left, height - 1 - (int(spot.get("y", 0)) - low)
        count = int(float(o.get("count") or o.get("amount") or 1))
        # what the port has no way to check is taken as done
        code = KINDS.index(kind) if kind in KINDS and what >= 0 else -1
        ticks = int(float(o.get("duration", 0))) if kind == "Timer" else 0
        parents = sum(1 << p for p in map(int, o.get("parents", [])) if p < 32)
        hidden = o.get("hidden") == "true"
        marks = [m["text"] for m in o.get("markers", []) if m.get("class") in ("Text", "ShapeText") and m.get("text")]
        head = o.get("text", "")
        said = []
        for lang in (0, 1):
            title = text(head, lang) if head else ""
            body = "\n".join(dict.fromkeys(filter(None, (text(m, lang) for m in marks))))
            said.append("\n".join((title + "\n" + body).strip().split("\n")[:4]))
        entries.append("{%d, %d, %d, %d, %d, %d, 0x%xu, %d, {%s, %s}}" % (
            code, max(what, 0), count, ticks, x, y, parents, hidden, *(json.dumps(s, ensure_ascii=False) for s in said)))
    tables.append(f"static const Objective OBJECTIVES_{number}[] = {{\n    " + ",\n    ".join(entries) + "};")
    sectors[number] = len(entries)
    print(f"{name}: {len(entries)} objectives")

out = ["// generated by tools/gen_objectives.py from the game's maps and bundles, do not edit",
       "enum { " + ", ".join("OBJ_" + k.upper() for k in KINDS) + " };",
       "typedef struct { int kind, what, count, ticks, x, y; unsigned parents; int hidden; const char *text[2]; } Objective;"]
out += tables
out.append("static const struct { int sector, count; const Objective *list; } OBJECTIVES[] = {")
out += [f"    {{{n}, {c}, OBJECTIVES_{n}}}," for n, c in sectors.items()] + ["    {-1, 0, 0}};"]
(root / "source/objectives_gen.h").write_text("\n".join(out) + "\n")
