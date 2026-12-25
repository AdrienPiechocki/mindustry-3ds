"""What feeds what in an enemy base: belts, pipes and power lines, worked out once from the map. GPL-3.0.

Each enemy building gets flags (what it needs, what it gives) and the links are listed, so the game
only has to walk them again when a building falls."""
import struct, zlib

NEED_POWER, NEED_ITEM, NEED_LIQUID, GIVE_ITEM, GIVE_POWER, GIVE_LIQUID = 1, 2, 4, 8, 16, 32
ITEM, LIQUID, POWER = 0, 1, 2
SIDES = ((1, 0), (0, 1), (-1, 0), (0, -1))                 # screen: east, south, west, north

BELTS = ("Conveyor", "ArmoredConveyor", "StackConveyor", "Duct")
PIPES = ("Conduit", "ArmoredConduit")
ITEM_SPREAD = ("Router", "DuctRouter", "StackRouter", "Junction", "DuctJunction", "Sorter", "OverflowGate", "OverflowDuct",
               "ItemBridge", "BufferedItemBridge", "DuctBridge", "MassDriver", "Unloader", "DirectionalUnloader")
LIQUID_SPREAD = ("LiquidRouter", "LiquidJunction", "LiquidBridge", "DirectionLiquidBridge")
DRILLS = ("Drill", "BurstDrill", "BeamDrill", "WallCrafter")
PUMPS = ("Pump", "SolidPump", "Fracker", "LiquidSource")
STORAGE = ("StorageBlock", "CoreBlock")
BRIDGES = ("ItemBridge", "BufferedItemBridge", "DuctBridge", "LiquidBridge", "DirectionLiquidBridge")
ITEM_NEEDS = ("ItemTurret", "UnitFactory", "Reconstructor", "ConsumeGenerator", "NuclearReactor", "ImpactReactor",
              "UnitAssembler", "VariableReactor")
LIQUID_NEEDS = ("LiquidTurret", "ContinuousLiquidTurret")

def generator(b):
    c = b.get("class", "")
    return bool(b.get("outputsPower")) and ("Generator" in c or "Reactor" in c or c == "PowerSource")

def flags(b):
    c = b.get("class", "")
    f = 0
    if b.get("consumesPower") and b.get("hasPower") and not generator(b) and c not in BELTS: f |= NEED_POWER
    if c in ITEM_NEEDS: f |= NEED_ITEM
    if c in LIQUID_NEEDS: f |= NEED_LIQUID
    if c in DRILLS or c in ("CoreBlock", "ItemSource"): f |= GIVE_ITEM
    if generator(b): f |= GIVE_POWER
    if c in PUMPS: f |= GIVE_LIQUID
    return f

def powered(b):
    return bool(b.get("hasPower") or b.get("consumesPower") or b.get("outputsPower"))

def links(buildings, blocks):
    """buildings: (name, x, y of the bottom-left tile on screen, size, facing on screen)."""
    at = {}
    for n, (name, x, y, size, _) in enumerate(buildings):
        for dy in range(size):
            for dx in range(size): at[x + dx, y - dy] = n

    def around(n):
        """(neighbour, side of n it is on)"""
        name, x, y, size, _ = buildings[n]
        seen = set()
        for k in range(size):
            for side, tile in enumerate(((x + size, y - k), (x + k, y + 1), (x - 1, y - k), (x + k, y - size))):
                m = at.get(tile)
                if m is not None and m != n and m not in seen:
                    seen.add(m)
                    yield m, side

    out = set()
    kind = [blocks[b[0]].get("class", "") for b in buildings]

    def accepts(m, from_side, what):
        """Whether m takes what comes from a neighbour sitting on its opposite of from_side."""
        b, c = blocks[buildings[m][0]], kind[m]
        belts, spread = (BELTS, ITEM_SPREAD) if what == ITEM else (PIPES, LIQUID_SPREAD)
        if c in belts: return buildings[m][4] != (from_side + 2) % 4       # not through its mouth
        if c in spread: return True
        if what == ITEM:
            return bool(b.get("acceptsItems") or b.get("hasItems")) and c not in DRILLS and c != "CoreBlock"
        return bool(b.get("hasLiquids")) and c not in PUMPS

    for n, (name, x, y, size, facing) in enumerate(buildings):
        b, c = blocks[name], kind[n]
        for what, belts, spread in ((ITEM, BELTS, ITEM_SPREAD), (LIQUID, PIPES, LIQUID_SPREAD)):
            sends = (c in spread or (what == ITEM and (c in DRILLS or c == "ItemSource" or bool(b.get("outputItems"))))
                     or (what == LIQUID and (c in PUMPS or bool(b.get("outputsLiquid")) and c not in belts)))
            if c in belts:
                m = at.get((x + SIDES[facing][0], y + SIDES[facing][1]))
                if m is not None and accepts(m, facing, what): out.add((n, m, what))
            elif sends:
                for m, side in around(n):
                    if accepts(m, side, what): out.add((n, m, what))
        for m, _ in around(n):
            other = kind[m]
            if c in STORAGE and other in ("Unloader", "DirectionalUnloader"): out.add((n, m, ITEM))
            if c == "CoreBlock" and other == "StorageBlock": out.add((n, m, ITEM))
            if powered(b) and powered(blocks[buildings[m][0]]): out.add((min(n, m), max(n, m), POWER))
        reach = 0
        if c in BRIDGES: reach = int(b.get("range") or 4)
        if reach:                                             # the other ends it could be linked to
            for dx, dy in SIDES:
                for k in range(2, reach + 1):
                    m = at.get((x + dx * k, y + dy * k))
                    if m is not None and buildings[m][0] == name: out.add((n, m, ITEM if "Liquid" not in c else LIQUID))
        if c == "MassDriver":
            far = (b.get("range") or 440) / 8
            for m, o in enumerate(buildings):
                if m != n and o[0] == name and (o[1] - x) ** 2 + (o[2] - y) ** 2 <= far * far: out.add((n, m, ITEM))
    # power nodes reach everything powered within range, beam nodes along straight lines
    ends = [(n, b[1] + (b[3] - 1) / 2, b[2] - (b[3] - 1) / 2, b[3]) for n, b in enumerate(buildings) if powered(blocks[b[0]])]
    group = list(range(len(buildings)))                   # what already touches, to link what does not first
    def root(n):
        while group[n] != n: group[n] = n = group[group[n]]
        return n
    for a, b_, what in out:
        if what == POWER: group[root(a)] = root(b_)
    cells = {}
    for m, mx, my, other in ends: cells.setdefault((int(mx) // 16, int(my) // 16), []).append((m, mx, my, other))
    for n, x, y, size in ends:
        b, c = blocks[buildings[n][0]], kind[n]
        if c == "PowerNode":                                  # as many links as the game's node holds
            far, most = (b.get("laserRange") or 6), int(b.get("maxNodes") or 10)
            span = int(far) // 16 + 1
            near = sorted(((mx - x) ** 2 + (my - y) ** 2, m) for gx in range(int(x) // 16 - span, int(x) // 16 + span + 1)
                          for gy in range(int(y) // 16 - span, int(y) // 16 + span + 1)
                          for m, mx, my, other in cells.get((gx, gy), ())
                          if m != n and (mx - x) ** 2 + (my - y) ** 2 <= (far + other / 2 - 0.5) ** 2)
            taken, rest = [], []
            for _, m in near:
                if len(taken) < most and root(m) != root(n):
                    group[root(m)] = root(n)
                    taken.append(m)
                else: rest.append(m)
            for m in taken + rest[:max(0, min(most - len(taken), 4))]: out.add((min(n, m), max(n, m), POWER))
        elif c in ("BeamNode", "LongPowerNode"):
            far = int(b.get("range") or b.get("laserRange") or 10)
            bx, by = buildings[n][1], buildings[n][2]
            for dx, dy in SIDES:
                for k in range(1, far + size):
                    m = at.get((bx + dx * k, by + dy * k))
                    if m is not None and m != n and powered(blocks[buildings[m][0]]):
                        out.add((min(n, m), max(n, m), POWER))
                        break
    return sorted(out)

def write(path, buildings, blocks):
    pairs = links(buildings, blocks)
    data = bytes(flags(blocks[b[0]]) for b in buildings) + b"".join(struct.pack("<3H", *p) for p in pairs)
    with open(path, "wb") as f:
        f.write(struct.pack("<II", len(buildings), len(pairs)) + zlib.compress(data, 9))
    return len(pairs)
