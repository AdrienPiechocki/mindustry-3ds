#!/usr/bin/env python3
"""Write source/objectives_gen.h from the objectives of each sector's map and the game's bundles.
Usage: gen_objectives.py <Mindustry checkout> <project dir>
The first two sectors are left out: the port's tutorial covers them.
"""
import io, json, re, struct, sys, textwrap, zipfile, zlib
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

KINDS = ["Timer", "BuildCount", "UnitCount", "CoreItem", "Item", "Produce", "DestroyBlock", "DestroyBlocks", "CommandMode",
         "DestroyUnits"]
flags = {}                                       # sector name -> flag -> the objective that raises it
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
    for n, o in enumerate(listed_[:32]):
        kind, what, count, x, y = o["class"], 0, 1, 0, 0
        raised = o.get("flagsAdded") or []
        for flag in raised: flags.setdefault(name, {})[flag] = n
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
        entries.append("{%d, %d, %d, %d, %d, %d, 0x%xu, %d, %d, {%s, %s}}" % (
            code, max(what, 0), count, ticks, x, y, parents, hidden, bool(raised), *(json.dumps(s, ensure_ascii=False) for s in said)))
    tables.append(f"static const Objective OBJECTIVES_{number}[] = {{\n    " + ",\n    ".join(entries) + "};")
    sectors[number] = len(entries)
    print(f"{name}: {len(entries)} objectives")

out = ["// generated by tools/gen_objectives.py from the game's maps and bundles, do not edit",
       "enum { " + ", ".join("OBJ_" + k.upper() for k in KINDS) + " };",
       "typedef struct { int kind, what, count, ticks, x, y; unsigned parents; int hidden, event; const char *text[2]; } Objective;"]
out += tables
out.append("static const struct { int sector, count; const Objective *list; } OBJECTIVES[] = {")
out += [f"    {{{n}, {c}, OBJECTIVES_{n}}}," for n, c in sectors.items()] + ["    {-1, 0, 0}};"]
(root / "source/objectives_gen.h").write_text("\n".join(out) + "\n")

# ---- what the maps' world processors do, by hand from their code (map coordinates, y up)
EVERY = None                                     # the whole map
def area(x=0, y=0, w=0, h=0): return ("AREA", x, y, w, h)
def on(flag): return ("GOAL", flag)
def minute(n): return ("MINUTE", n)
def make(x, y): return ("ENABLE", x, y, 0, 0)    # the factory or reconstructor there starts working
SCRIPTS = {
    "onset": [(("START",), area(224, 67, 89, 79)), (on("defDone"), area(224, 67, 119, 144)),
              (on("openMap"), area(224, 67, 119, 293)), (on("defStart"), ("SPAWN", 290, 147, "stell", 2))],
    "aegis": [(("START",), area(0, 0, 400, 171)), (on("beginBuild"), area(0, 0, 400, 400)),
              (on("beginBuild"), make(93, 231)), (minute(9), make(96, 228))],
    "intersect": [(("WAVE", 1), ("BLAST", 293, 285, 7, 500))],
    "basin": [(("START",), "limit"), (on("nuke1"), area()), (on("nuke1"), ("BLAST", 338, 377, 52, 5000))],
    "marsh": [(("START",), "limit"), (on("setupComplete"), area())],
    "peaks": [(("START",), "limit"), (on("openMap"), area()), (on("setupFinished"), make(182, 191)),
              (on("setupFinished"), make(135, 305))],
    "caldera-erekir": [(minute(5), make(309, 184))],
    "stronghold": [(("START",), "limit"), (on("expandMap"), area()), (on("units1"), make(502, 400)),
                   (on("units2"), make(509, 246)), (on("units2"), make(314, 179)), (on("units3"), make(224, 363)),
                   (on("units4"), make(95, 492)), (on("units5"), make(95, 502)), (on("beginAirProduction"), make(196, 499))],
    "siege": [(("START",), "limit"), (on("def"), area())]
             + [(on(f), make(*p)) for f, p in (("u1", (327, 314)), ("u1", (331, 314)), ("u2", (283, 497)), ("u2", (287, 497)),
                                               ("u2", (231, 441)), ("u2", (235, 441)))],
    "crossroads": [(on(f), make(*p)) for f, p in (("u1", (504, 250)), ("u2", (483, 86)), ("u3", (342, 97)), ("u4", (108, 273)))],
    "origin": [(on(f), make(*p)) for f, many in (
                   ("u1", ((166, 487), (162, 487), (164, 495), (30, 280), (343, 490))), ("u2", ((105, 251), (340, 484))),
                   ("u3", ((370, 305), (343, 477))), ("u4", ((520, 410), (510, 165), (178, 103))), ("u5", ((502, 165), (466, 164))))
               for p in many]
              + [(("GONE", 356, 306), ("BLAST", 480, 250, 10, 10000)), (("GONE", 356, 306), ("WAVE", 480, 250, 0, 0)),
                 (("LASTCORE",), ("WAVE", 480, 250, 0, 0))],
}
CONTENT = {b["name"]: b for b in json.load(zipfile.ZipFile(root / "data/content-160.9.zip").open("block.json"))
           if b and b["name"].endswith(("fabricator", "assembler"))}
WHEN = ["START", "GOAL", "MINUTE", "WAVE", "GONE", "LASTCORE"]
DOES = ["AREA", "SPAWN", "BLAST", "ENABLE", "WAVE"]

out = ["// generated by tools/gen_objectives.py from the game's maps, do not edit",
       "enum { " + ", ".join("WHEN_" + k for k in WHEN) + " };",
       "enum { " + ", ".join("DO_" + k for k in DOES) + " };",
       "typedef struct { int when, at, gx, gy, does, x, y, w, h; } Script;    // screen coordinates"]
table = []
for number, name in enumerate(names):
    if name not in SCRIPTS: continue
    path, first = msav.map_of(repo, root, name), []
    width, height = msav.read(path, first=first)[:2]
    left, low = msav.offset(path)
    def at(x, y): return int(x) - left, height - 1 - (int(y) - low)
    rows = []
    for when, what in SCRIPTS[name]:
        kind, trigger, gx, gy = when[0], 0, 0, 0
        if kind == "GOAL":
            if when[1] not in flags.get(name, {}): raise SystemExit(f"{name}: no objective raises {when[1]}")
            trigger = flags[name][when[1]]
        elif kind in ("MINUTE", "WAVE"): trigger = when[1]
        elif kind == "GONE": gx, gy = at(*when[1:])
        x = y = w = h = 0
        if what == "limit" or what[0] == "AREA":
            does = "AREA"
            if what == "limit": rect = tuple(first)
            else: rect = what[1:] if what[3] else (0, 0, 10000, 10000)
            x0, y0 = max(rect[0] - left, 0), max(height - (rect[1] - low) - rect[3], 0)
            x1, y1 = min(rect[0] - left + rect[2], width), min(height - (rect[1] - low), height)
            x, y, w, h = x0, y0, x1 - x0, y1 - y0
        else:
            does = what[0]
            x, y = at(what[1], what[2])
            if does == "ENABLE":                           # named by its bottom-left tile, as the port does
                blocks = msav.read(path)[4]
                block = blocks[(height - 1 - y) * width + x]
                if block not in CONTENT: raise SystemExit(f"{name}: nothing to start at {what}")
                reach = (CONTENT[block].get("size", 1) - 1) // 2
                x, y = x - reach, y + reach
            if does == "SPAWN": w, h = UNITS.index(what[3]), what[4]
            elif does == "BLAST": w, h = what[3], what[4]
            if not (0 <= x < width and 0 <= y < height): raise SystemExit(f"{name}: {what} is off the map")
        rows.append("{%s, %d, %d, %d, %s, %d, %d, %d, %d}" % ("WHEN_" + kind, trigger, gx, gy, "DO_" + does, x, y, w, h))
    assert len(rows) <= 32
    out.append(f"static const Script SCRIPT_{number}[] = {{\n    " + ",\n    ".join(rows) + "};")
    table.append(f"    {{{number}, {len(rows)}, SCRIPT_{number}}},")
out += ["static const struct { int sector, count; const Script *list; } SCRIPTS[] = {"] + table + ["    {-1, 0, 0}};"]
(root / "source/scripts_gen.h").write_text("\n".join(out) + "\n")
