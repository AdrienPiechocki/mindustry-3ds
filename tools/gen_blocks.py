#!/usr/bin/env python3
"""Write source/blocks_gen.h from the data extracted from the game (data/content-*.zip).
Usage: gen_blocks.py <project dir>
"""
import json, math, sys, zipfile
from pathlib import Path

root = Path(sys.argv[1])
z = zipfile.ZipFile(root / "data/content-160.9.zip")
blocks = {b["name"]: b for b in json.load(z.open("block.json"))}
units = {u["name"]: u for u in json.load(z.open("unit.json"))}

# order = tool numbers used by the game
NAMES = ["conveyor", "mechanical-drill", "duo", "copper-wall", "router", "junction",
         "copper-wall-large", "scatter", "scorch", "graphite-press", "pneumatic-drill",
         "power-node", "combustion-generator", "mender",
         "mechanical-pump", "conduit", "liquid-router", "liquid-junction", "steam-generator", "kiln", "silicon-smelter",
         "hail", "salvo", "ground-factory",
         "laser-drill", "titanium-wall", "titanium-wall-large", "thorium-wall", "thorium-wall-large", "arc", "lancer", "ripple", "fuse", "air-factory", "additive-reconstructor", "multiplicative-reconstructor",
         "titanium-conveyor", "bridge-conveyor", "sorter", "inverted-sorter", "overflow-gate", "underflow-gate", "distributor",
         "container", "vault", "unloader", "bridge-conduit", "battery", "battery-large", "power-node-large", "solar-panel",
         "wave", "tsunami", "parallax", "segment", "swarmer", "cyclone", "spectre", "meltdown", "foreshadow", "shock-mine", "door", "door-large", "scrap-wall", "scrap-wall-large", "plastanium-wall", "plastanium-wall-large", "surge-wall", "surge-wall-large", "phase-wall", "phase-wall-large", "mend-projector", "overdrive-projector", "overdrive-dome", "force-projector", "repair-point", "repair-turret", "oil-extractor", "plastanium-compressor", "surge-smelter", "phase-weaver",
         "pyratite-mixer", "blast-mixer", "cultivator", "spore-press", "coal-centrifuge", "multi-press", "silicon-crucible", "pulverizer", "melter", "separator", "disassembler", "cryofluid-mixer", "incinerator", "rotary-pump", "impulse-pump", "water-extractor", "liquid-container", "liquid-tank", "pulse-conduit", "plated-conduit", "phase-conduit", "blast-drill", "phase-conveyor", "armored-conveyor", "differential-generator", "rtg-generator", "thorium-reactor", "impact-reactor", "solar-panel-large", "surge-tower", "scrap-wall-huge", "scrap-wall-gigantic",
         "naval-factory", "exponential-reconstructor", "tetrative-reconstructor",
         "core-foundation", "core-nucleus", "advanced-launch-pad", "landing-pad", "interplanetary-accelerator", "mass-driver", "plastanium-conveyor",
         "duct", "duct-router", "duct-bridge", "overflow-duct", "plasma-bore", "cliff-crusher", "turbine-condenser", "beam-node",
         "beryllium-wall", "beryllium-wall-large", "breach", "silicon-arc-furnace", "tank-fabricator",
         "reinforced-conduit", "vent-condenser", "impact-drill", "tungsten-wall", "tungsten-wall-large", "diffuse", "ship-fabricator", "mech-fabricator", "electrolyzer", "tank-refabricator",
         "mech-refabricator", "ship-refabricator",
         "reinforced-pump", "oxidation-chamber", "electric-heater", "slag-heater", "phase-heater", "heat-redirector", "small-heat-redirector", "heat-router", "carbide-crucible", "surge-crucible", "phase-synthesizer", "atmospheric-concentrator", "cyanogen-synthesizer",
         "sublimate", "titan", "disperse", "afflict", "lustre", "scathe", "smite", "malign",
         "prime-refabricator", "tank-assembler", "ship-assembler", "mech-assembler", "basic-assembler-module",
         "blast-door", "reinforced-surge-wall", "reinforced-surge-wall-large", "shielded-wall", "carbide-wall", "carbide-wall-large", "reinforced-liquid-junction", "reinforced-bridge-conduit", "reinforced-liquid-router", "reinforced-liquid-container", "reinforced-liquid-tank", "reinforced-container", "reinforced-vault", "duct-unloader", "slag-incinerator",
         "armored-duct", "surge-conveyor", "surge-router", "underflow-duct",
         "large-plasma-bore", "eruption-drill", "large-cliff-crusher", "chemical-combustion-chamber", "pyrolysis-generator", "flux-reactor", "neoplasia-reactor",
         "beam-tower", "beam-link", "unit-repair-tower", "regen-projector", "build-tower", "shockwave-tower", "core-citadel", "core-acropolis",
         "reinforced-payload-conveyor", "reinforced-payload-router", "payload-mass-driver", "large-payload-mass-driver", "payload-loader", "payload-unloader", "constructor", "large-constructor", "small-deconstructor", "deconstructor", "unit-cargo-loader", "unit-cargo-unload-point", "thermal-generator", "diode", "radar",
         "message", "switch", "micro-processor", "logic-processor", "hyper-processor", "memory-cell", "memory-bank", "logic-display", "large-logic-display", "reinforced-message"]
ITEMS = ["copper", "lead", "sand", "coal", "scrap", "graphite", "metaglass", "silicon", "titanium", "thorium", "plastanium", "phase-fabric", "surge-alloy", "pyratite", "blast-compound", "spore-pod",
         "beryllium", "tungsten", "oxide", "carbide"]     # ids from 1
SECTORS = (Path(__file__).parent / "sectors.txt").read_text().split()
SHORT = {"surge-alloy": "SURGE", "phase-fabric": "PHASE", "blast-compound": "BLAST", "spore-pod": "SPORE"}
def ident(item): return SHORT.get(item, item.upper())
def amounts(stacks):
    got = {s["item"]: s["amount"] for s in stacks}
    assert set(got) <= set(ITEMS), got
    return "{0, " + ", ".join(str(got.get(i, 0)) for i in ITEMS) + "}"
out = ["// generated by tools/gen_blocks.py from the game's own data, do not edit",
       "typedef struct { const char *name; int cost[ITEM_COUNT], size, health; float speed; int buildTicks, priority, solid; } BlockDef;",
       f"static const BlockDef BLOCKS[{len(NAMES)}] = {{"]
for n in NAMES:
    b = blocks[n]
    out.append(f'    {{"{n}", {amounts(b["requirements"])}, {b.get("size", 1)}, {b["health"]}, '
               f'{0.2 if n == "plastanium-conveyor" else 0.125 if n == "duct" else 0.125 if n == "armored-duct" else 0.2 if n == "surge-conveyor" else float(b.get("speed") or 0)}f, {max(1, round(b["buildTime"] / units["alpha"]["buildSpeed"]))}, '
               f'{int(b.get("priority") or 0)}, {int(bool(b.get("solid")))}}},')
out.append("};")
drill, duo, junction = blocks["mechanical-drill"], blocks["duo"], blocks["junction"]
for key, value in [("DRILL_TIME", drill["drillTime"]), ("DRILL_HARDNESS_TIME", drill["hardnessDrillMultiplier"]),
                   ("DUO_RANGE", duo["range"] / 8), ("DUO_MAX_AMMO", duo["maxAmmo"]),
                  
                   ("JUNCTION_TIME", junction["speed"]), ("JUNCTION_CAPACITY", junction["capacity"])]:
    whole = key not in ("DRILL_TIME", "DRILL_HARDNESS_TIME", "DUO_RANGE")
    out.append(f"#define {key} {int(value)}" if whole else f"#define {key} ((float){value:g})")
pdrill, press, scatter, scorch = (blocks[n] for n in ("pneumatic-drill", "graphite-press", "scatter", "scorch"))
ammo = {n: dict(blocks[n]["ammoTypes"]) for n in ("scatter", "scorch")}
out.append(f"#define PDRILL_TIME ((float){pdrill['drillTime']:g})")
out.append(f"#define PDRILL_HARDNESS_TIME ((float){pdrill['hardnessDrillMultiplier']:g})")
out.append(f"#define PRESS_TIME {int(press['craftTime'])}")
out.append(f"#define PRESS_COAL {press['consumers'][0]['items'][0]['amount']}")
for key, block in (("SCATTER", scatter), ("SCORCH", scorch)):
    out.append(f"#define {key}_RELOAD {int(block['reload'])}")
    out.append(f"#define {key}_RANGE ((float){block['range'] / 8:g})")
    out.append(f"#define {key}_MAX_AMMO {block['maxAmmo']}")
out.append(f"#define SCATTER_SPREAD ((float){scatter['inaccuracy'] * 3.14159265 / 180:.4f})")
out.append(f"#define SCORCH_DAMAGE ((float){ammo['scorch']['coal']['damage']:g})")
out.append(f"#define SCORCH_MULTIPLIER {int(ammo['scorch']['coal']['ammoMultiplier'])}")
# flak shells: item, units per item, ticks between shots, speed, direct and splash damage, radius
out.append("typedef struct { int item, multiplier, reload; float speed, damage, splash, radius; int frags; float fragDamage, fragSpeed; int fragLife; } FlakDef;")
out.append("static const FlakDef FLAK[3] = {")
for item in ("lead", "scrap", "metaglass"):
    a = ammo["scatter"][item]
    out.append(f"    {{ITEM_{ident(item)}, {int(a['ammoMultiplier'])}, {round(scatter['reload'] / a['reloadMultiplier'])}, "
               f"(float){a['speed'] / 8:g}, (float){a['damage']:g}, (float){a['splashDamage']:g}, "
               f"(float){a['splashDamageRadius'] / 8:g}, {a['fragBullets'] if a.get('fragBullet') else 0}, "
               f"(float){(a.get('fragBullet') or {}).get('damage', 0):g}, (float){(a.get('fragBullet') or {}).get('speed', 0) / 8:g}, "
               f"{int((a.get('fragBullet') or {}).get('lifetime', 0))}}},")
out.append("};")
out.append(f"#define FLAK_TRIGGER ((float){ammo['scatter']['lead']['explodeRange'] / 8:g})")
out.append(f"#define FLAK_DELAY {int(ammo['scatter']['lead']['explodeDelay'])}")
# hp, speed, armor, range (tiles), damage and reload for one volley
UNIT_NAMES = ["dagger", "mace", "flare", "crawler", "zenith", "nova", "atrax", "spiroct", "fortress", "horizon", "pulsar",
              "poly", "mega", "quad", "oct", "quasar", "vela", "corvus", "antumbra", "eclipse", "scepter", "reign",
              "arkyid", "toxopid", "risso", "minke", "bryde", "sei", "omura", "retusa", "oxynoe", "cyerce", "aegires",
              "navanax", "mono", "stell", "elude", "merui", "avert", "locus", "cleroi",
              "precept", "anthicus", "obviate", "vanquish", "conquer", "quell", "disrupt", "tecta", "collaris"]
NAVAL = ("risso", "minke", "bryde", "sei", "omura", "retusa", "oxynoe", "cyerce", "aegires", "navanax")
# bullet speeds of the first units, as tuned for them; the others come from their first weapon
SPEEDS = {"mace": 0.525, "nova": 0.65, "spiroct": 2.0, "pulsar": 2.0, "fortress": 0.25}
for n in UNIT_NAMES[:11]: SPEEDS.setdefault(n, 0.3125)
def hit(bullet):
    if bullet.get("spawnUnit"):                        # a missile: what counts is its warhead
        u = bullet["spawnUnit"]
        u = units[u if isinstance(u, str) else u["name"]]
        return max((hit(w["bullet"]) for w in u["weapons"] if w.get("bullet") and not w["bullet"].get("spawnUnit")), default=0)
    return (bullet.get("damage") or 0) + max(bullet.get("splashDamage") or 0, 0)
out.append(f"#define UNIT_TYPES {len(UNIT_NAMES)}")
out.append("#define UNIT_STATS_TABLE \\")
for n in UNIT_NAMES:
    u = units[n]
    weapons = [w for w in u["weapons"] if w.get("bullet")]
    reload = max(float(weapons[0].get("reload") or 60), 1) if weapons else 60
    damage = 0
    for w in weapons:
        own = hit(w["bullet"]) if n in ("zenith", "fortress", "horizon") or n not in UNIT_NAMES[:11] else (w["bullet"].get("damage") or 0)
        damage += own * ((w.get("shoot") or {}).get("shots") or 1) * reload / max(float(w.get("reload") or 60), 1)
    if n in UNIT_NAMES[:11]:                              # as tuned for the first sectors
        bullet = weapons[0]["bullet"]
        shots = (weapons[0].get("shoot") or {}).get("shots") or 1
        reload = weapons[0]["reload"] / len(u["weapons"])
        if n in ("zenith", "fortress", "horizon"): bullet = dict(bullet, damage=hit(bullet))
        damage = bullet.get("splashDamage") if n == "crawler" else bullet["damage"] * shots
        reload = int(reload)
    speed = SPEEDS.get(n) or (min(max((weapons[0]["bullet"].get("speed") or 16) / 8, 0.2), 2.0) if weapons else 0.3125)
    reach = (20 if n == "horizon" else 30 if n == "quad" else u["range"]) / 8
    legs = u.get("allowLegStep") and u.get("hovering")
    flags = (1 if u.get("flying") else 0) | (2 if n in NAVAL else 0) | (0 if u.get("targetAir", True) else 4) | (8 if legs else 0) | (16 if u.get("hovering") and not legs else 0)
    out.append(f"    {{(float){u['health']:g}, (float){u['speed'] / 8:g}, (float){u['armor']:g}, (float){reach:g}, "
               f"(float){damage:.4g}, {round(reload)}, (float){speed:g}, {flags}}}, \\")
out.append("")
# the share of a unit's damage that spreads around where its shot lands, and how far (tiles)
out.append("static const float UNIT_SPLASH[UNIT_TYPES][2] = {")
for n in UNIT_NAMES:
    total = spread = radius = 0.0
    for w in units[n]["weapons"]:
        b = w.get("bullet")
        if not b or n == "crawler": continue
        if b.get("spawnUnit"):
            m = b["spawnUnit"]
            m = units[m if isinstance(m, str) else m["name"]]
            b = max((x["bullet"] for x in m["weapons"] if x.get("bullet")), key=hit)
        rate = ((w.get("shoot") or {}).get("shots") or 1) / max(float(w.get("reload") or 60), 1)
        area = max(b.get("splashDamage") or 0, 0)
        total += hit(b) * rate
        spread += area * rate
        if area: radius = max(radius, (b.get("splashDamageRadius") or 0) / 8)
    out.append(f"    {{{spread / total if total else 0:.3f}f, {radius:.3f}f}},")
out.append("};")

out.append("static const float UNIT_HIT[UNIT_TYPES] = {" + ", ".join(f"(float){units[n].get('hitSize') or 8:g}" for n in UNIT_NAMES) + "};")

# every turret an enemy base may hold
TURRET_NAMES = ["duo", "scatter", "scorch", "hail", "arc", "wave", "lancer", "salvo", "swarmer", "cyclone", "ripple",
                "fuse", "spectre", "meltdown", "foreshadow", "parallax", "segment", "tsunami", "breach", "diffuse", "sublimate", "disperse",
                "afflict", "titan", "scathe", "smite", "lustre", "malign"]
FALLBACK = {"arc": 20, "lancer": 140, "meltdown": 300, "foreshadow": 1350, "parallax": 5, "segment": 0, "wave": 4,
            "tsunami": 8, "fuse": 66,
            "scathe": 1500, "lustre": 157}                           # its missile carries the blast
out.append("typedef struct { float range, speed, damage; int reload, air, ground; float rotate, cone, spread; } FoeTurret;")
out.append(f"static const FoeTurret FOE_TURRETS[{len(TURRET_NAMES)}] = {{")
for n in TURRET_NAMES:
    b = blocks[n]
    ammo = b.get("ammoTypes")
    bullet = ammo[0][1] if ammo else b.get("shootType") or {}
    shots = (b.get("shoot") or {}).get("shots") or 1
    damage = (hit(bullet) or FALLBACK.get(n, 10)) * (1 if n == "fuse" else shots)
    if bullet.get("continuous"):                      # a flame held on the target, not shot by shot
        damage *= max(round(b.get("reload") or 30), 2) / bullet["damageInterval"]
    speed = min(max((bullet.get("speed") or 16) / 8, 0.2), 2.0)
    out.append(f"    {{(float){b.get('range', 100) / 8:g}, (float){speed:g}, (float){damage:g}, "
               f"{max(round(b.get('reload') or 30), 2)}, {int(bool(b.get('targetAir', True)))}, "
               f"{int(bool(b.get('targetGround', True)))}, (float){math.radians(b.get('rotateSpeed') or 5):.5f}, "
               f"(float){math.radians(b.get('shootCone') or 8):.5f}, (float){math.radians(b.get('inaccuracy') or 0):.5f}}},     // {n}")
out.append("};")
node, gen, mender = (blocks[n] for n in ("power-node", "combustion-generator", "mender"))
out.append(f"#define NODE_RANGE ((float){node['laserRange']:g})")
out.append(f"#define BURN_TIME {int(gen['itemDuration'])}")
out.append(f"#define GENERATOR_POWER ((float){gen['powerProduction']:g})")
out.append(f"#define MENDER_POWER ((float){mender['consumers'][0]['usage']:g})")
out.append(f"#define MENDER_RELOAD {int(mender['reload'])}")
out.append(f"#define MENDER_RANGE ((float){mender['range'] / 8:g})")
out.append(f"#define MENDER_HEAL ((float){mender['healPercent'] / 100:g})")
pump, steam, kiln, smelter = (blocks[n] for n in ("mechanical-pump", "steam-generator", "kiln", "silicon-smelter"))
def water_use(b): return next(c["amount"] for c in b["consumers"] if c["class"] in ("ConsumeLiquid", "ConsumeCoolant"))
def power_use(b): return next(c["usage"] for c in b["consumers"] if c["class"] == "ConsumePower")
out.append(f"#define PUMP_RATE ((float){pump['pumpAmount']:.7f})")
for key, name in (("PUMP", "mechanical-pump"), ("CONDUIT", "conduit"), ("LROUTER", "liquid-router"), ("STEAM", "steam-generator"),
                  ("DRILL", "mechanical-drill"), ("PDRILL", "pneumatic-drill"), ("TURRET", "duo")):
    out.append(f"#define {key}_LIQUID ((float){blocks[name]['liquidCapacity']:g})")
for key, name in (("DRILL", "mechanical-drill"), ("PDRILL", "pneumatic-drill"), ("STEAM", "steam-generator")):
    out.append(f"#define {key}_WATER ((float){water_use(blocks[name]):.7f})")
for key, name in (("DUO", "duo"), ("SCATTER", "scatter"), ("SCORCH", "scorch")):
    use, boost = water_use(blocks[name]), blocks[name]["coolantMultiplier"]
    out.append(f"#define {key}_COOLANT ((float){use:.7f})")
    out.append(f"#define {key}_COOLING ((float){use * boost * 0.4:.6f})     // extra reload per tick, water")
out.append(f"#define DRILL_BOOST ((float){blocks['mechanical-drill']['liquidBoostIntensity'] ** 2:.4f})")
out.append(f"#define STEAM_POWER ((float){steam['powerProduction']:g})")
out.append(f"#define STEAM_BURN {int(steam['itemDuration'])}")
for key, b in (("KILN", kiln), ("SMELTER", smelter)):
    out.append(f"#define {key}_TIME {int(b['craftTime'])}")
    out.append(f"#define {key}_POWER ((float){power_use(b):g})")
    for stack in b["consumers"][0]["items"]:
        out.append(f"#define {key}_{stack['item'].upper()} {stack['amount']}")
hail, salvo = blocks["hail"], blocks["salvo"]
for key, block in (("HAIL", hail), ("SALVO", salvo)):
    out.append(f"#define {key}_RELOAD {int(block['reload'])}")
    out.append(f"#define {key}_RANGE ((float){block['range'] / 8:g})")
    out.append(f"#define {key}_MAX_AMMO {block['maxAmmo']}")
    use, boost = water_use(block), block["coolantMultiplier"]
    out.append(f"#define {key}_COOLANT ((float){use:.7f})")
    out.append(f"#define {key}_COOLING ((float){use * boost * 0.4:.6f})")
out.append(f"#define SALVO_SHOTS {salvo['shoot']['shots']}")
out.append(f"#define SALVO_DELAY {int(salvo['shoot']['shotDelay'])}")
# ammunition: item, units per item, ticks between shots, speed, damage, splash radius
out.append("typedef struct { int item, multiplier, reload; float speed, damage, radius, range, homing; } AmmoDef;")
for name, block, items in (("DUO", duo, ("copper", "graphite", "silicon")), ("HAIL", hail, ("graphite", "silicon", "pyratite")),
                           ("SALVO", salvo, ("copper", "graphite", "silicon", "thorium", "pyratite"))):
    types = dict(block["ammoTypes"])
    out.append(f"#define {name}_AMMOS {len(items)}")
    out.append(f"static const AmmoDef {name}_AMMO[{len(items)}] = {{")
    for item in items:
        a = types[item]
        damage = a["splashDamage"] if name == "HAIL" else a["damage"]
        out.append(f"    {{ITEM_{ident(item)}, {int(a['ammoMultiplier'])}, {round(block['reload'] / a['reloadMultiplier'])}, "
                   f"(float){a['speed'] / 8:g}, (float){damage:g}, (float){max(a['splashDamageRadius'], 0) / 8:g}, "
                   f"(float){a.get('rangeChange', 0) / 8:g}, (float){a.get('homingPower', 0):g}}},")
    out.append("};")
laser, ripple, fuse, arc, lancer = (blocks[n] for n in ("laser-drill", "ripple", "fuse", "arc", "lancer"))
out.append(f"#define LDRILL_TIME {int(laser['drillTime'])}")
out.append(f"#define LDRILL_WATER ((float){water_use(laser):.7f})")
out.append(f"#define LDRILL_LIQUID ((float){laser['liquidCapacity']:g})")
for key, block in (("ARC", arc), ("LANCER", lancer), ("RIPPLE", ripple), ("FUSE", fuse)):
    out.append(f"#define {key}_RELOAD {int(block['reload'])}")
    out.append(f"#define {key}_RANGE ((float){block['range'] / 8:g})")
    if key in ("ARC", "LANCER"):
        out.append(f"#define {key}_POWER ((float){power_use(block):g})")
        out.append(f"#define {key}_DAMAGE ((float){block['shootType']['damage']:g})")
    else:
        out.append(f"#define {key}_MAX_AMMO {block['maxAmmo']}")
for name, block, items in (("RIPPLE", ripple, ("graphite", "silicon", "pyratite", "blast-compound")), ("FUSE", fuse, ("titanium", "thorium"))):
    types = dict(block["ammoTypes"])
    out.append(f"#define {name}_AMMOS {len(items)}")
    out.append(f"static const AmmoDef {name}_AMMO[{len(items)}] = {{")
    for item in items:
        a = types[item]
        damage = a["splashDamage"] if name == "RIPPLE" else a["damage"]
        out.append(f"    {{ITEM_{ident(item)}, {int(a['ammoMultiplier'])}, {round(block['reload'] / a.get('reloadMultiplier', 1))}, "
                   f"(float){max(a['speed'] / 8, 0.1):g}, (float){damage:g}, (float){max(a['splashDamageRadius'], 0) / 8:g}, 0, 0}},")
    out.append("};")
# stores, bridges, unloaders and the rest of the power blocks
def capacity(n): return next(c["capacity"] for c in blocks[n]["consumers"] if c["class"] == "ConsumePower")
out.append(f"#define CONTAINER_CAPACITY {int(blocks['container']['itemCapacity'])}")
out.append(f"#define VAULT_CAPACITY {int(blocks['vault']['itemCapacity'])}")
out.append(f"#define ERCONTAINER_CAPACITY {int(blocks['reinforced-container']['itemCapacity'])}")
out.append(f"#define ERVAULT_CAPACITY {int(blocks['reinforced-vault']['itemCapacity'])}")
out.append(f"#define ERLCONTAINER_LIQUID ((float){blocks['reinforced-liquid-container']['liquidCapacity']:g})")
out.append(f"#define ERLTANK_LIQUID ((float){blocks['reinforced-liquid-tank']['liquidCapacity']:g})")
out.append(f"#define BRIDGE_RANGE {int(blocks['bridge-conveyor']['range'])}")
out.append(f"#define UNLOADER_TICKS ((float){blocks['unloader']['speed']:g})")
out.append(f"#define BRIDGE_CONDUIT_LIQUID ((float){blocks['bridge-conduit']['liquidCapacity']:g})")
out.append(f"#define BATTERY_CAPACITY ((float){capacity('battery'):g})")
out.append(f"#define BIG_BATTERY_CAPACITY ((float){capacity('battery-large'):g})")
out.append(f"#define BIG_NODE_RANGE ((float){blocks['power-node-large']['laserRange']:g})")
out.append(f"#define SOLAR_POWER ((float){blocks['solar-panel']['powerProduction']:g})")
# what the factories and reconstructors need: unit made, unit taken, ticks, power, liquid per tick, up to four items
out.append("typedef struct { int from, to, ticks; float power, liquid; int item[4], amount[4]; } UnitPlan;")
plans, ranges = [], {}
def plan_of(block, source, unit, ticks, stacks):
    b = blocks[block]
    items = [(f"ITEM_{ident(s['item'])}", s["amount"]) for s in stacks] + [("ITEM_NONE", 0)] * 4
    liquid = next((c["amount"] for c in b["consumers"] if c["class"] == "ConsumeLiquid"), 0)
    first, count = ranges.get(block, (len(plans), 0))
    ranges[block] = (first, count + 1)
    plans.append(f"    {{{source}, UNIT_{unit.upper()}, {ticks}, (float){power_use(b):g}, (float){liquid:g}, "
                 f"{{{', '.join(i for i, _ in items[:4])}}}, {{{', '.join(str(n) for _, n in items[:4])}}}}},")
def upgrade(block): return next(c["items"] for c in blocks[block]["consumers"] if c["class"] == "ConsumeItems")
FACTORIES = ["ground-factory", "air-factory", "naval-factory", "tank-fabricator", "ship-fabricator", "mech-fabricator"]
for block in FACTORIES:
    for p in blocks[block]["plans"]:
        plan_of(block, "-1", p["unit"], int(p["time"]), p["requirements"])
RECONSTRUCTORS = ["additive-reconstructor", "multiplicative-reconstructor", "exponential-reconstructor", "tetrative-reconstructor",
                  "tank-refabricator", "mech-refabricator",
                  "ship-refabricator", "prime-refabricator"]
for block in RECONSTRUCTORS:
    for source, unit in blocks[block]["upgrades"]:
        plan_of(block, f"UNIT_{source.upper()}", unit, int(blocks[block]["constructTime"]), upgrade(block))
def materials(name, amount, into):
    if name in blocks:
        for s in blocks[name]["requirements"]: into[s["item"]] = into.get(s["item"], 0) + s["amount"] * amount
        return
    for block in FACTORIES:                            # a unit: what building it took, upgrades included
        for made in blocks[block]["plans"]:
            if made["unit"] == name:
                for s in made["requirements"]: into[s["item"]] = into.get(s["item"], 0) + s["amount"] * amount
                return
    for block in RECONSTRUCTORS:
        for source, unit in blocks[block]["upgrades"]:
            if unit == name:
                materials(source, amount, into)
                for s in upgrade(block): into[s["item"]] = into.get(s["item"], 0) + s["amount"] * amount
                return
    raise KeyError(name)
ASSEMBLERS = ["tank-assembler", "ship-assembler", "mech-assembler"]
for block in ASSEMBLERS:
    for plan in blocks[block]["plans"]:
        plan_of(block, "-1", plan["unit"], int(plan["time"]), [])     # units and walls: ASSEMBLY in attack.inc
out.append(f"#define PLAN_COUNT {len(plans)}")
out.append("static const UnitPlan PLANS[PLAN_COUNT] = {     // the factories' choices, then each reconstructor's upgrades")
out += plans
out.append("};")
for block in FACTORIES + RECONSTRUCTORS + ASSEMBLERS:
    key = block.replace("-factory", "").replace("-reconstructor", "").replace("tank-fabricator", "tankfab").replace("ship-fabricator", "shipfab").replace("mech-fabricator", "mechfab").replace("-refabricator", "refab").replace("-assembler", "assembler").upper()
    out.append(f"#define {key}_PLAN {ranges[block][0]}")
    out.append(f"#define {key}_PLANS {ranges[block][1]}")
    out.append(f"#define {key}_LIQUID ((float){blocks[block].get('liquidCapacity', 0):g})")
out.append(f"#define THERMAL_POWER ((float){blocks['thermal-generator']['powerProduction']:g})")
out.append(f"#define RADAR_POWER ((float){power_use(blocks['radar']):g})")
out.append(f"#define RADAR_RANGE {int(blocks['radar']['fogRadius'])}")
out.append(f"#define RADAR_TICKS {int(blocks['radar']['discoveryTime'])}")
out.append(f"#define PAD_CAPACITY {int(blocks['advanced-launch-pad']['itemCapacity'])}")
out.append(f"#define ADVPAD_TICKS ((float){blocks['advanced-launch-pad']['launchTime']:g})")
out.append(f"#define ADVPAD_OIL ((float){next(c['amount'] for c in blocks['advanced-launch-pad']['consumers'] if c['class'] == 'ConsumeLiquid'):g})")
out.append(f"#define ADVPAD_LIQUID ((float){blocks['advanced-launch-pad']['liquidCapacity']:g})")
out.append("#define LANDING_TICKS 1200")
out.append(f"#define LANDING_WATER ((float){next(c['amount'] for c in blocks['landing-pad']['consumers'] if c['class'] == 'ConsumeLiquid'):g})")
out.append(f"#define LANDING_LIQUID ((float){blocks['landing-pad']['liquidCapacity']:g})")
out.append(f"#define DRIVER_CAPACITY {int(blocks['mass-driver']['itemCapacity'])}")
out.append(f"#define DRIVER_RANGE ((float){blocks['mass-driver']['range'] / 8:g})")
out.append(f"#define DRIVER_RELOAD {int(blocks['mass-driver']['reload'])}")
for key, name in (("ADVPAD", "advanced-launch-pad"), ("DRIVER", "mass-driver"), ("ACCELERATOR", "interplanetary-accelerator")):
    out.append(f"#define {key}_POWER ((float){power_use(blocks[name]):g})")

# research cost and parent of each block, from the game's tech tree
tree = {}
def walk(node, parent):
    tree[node["content"]] = (parent, node)
    for child in node["children"]:
        walk(child, node["content"])
erekir = set()
for top in json.load(z.open("techtree.json")):
    before = set(tree)
    walk(top, None)
    if top["content"] == "core-bastion":
        erekir = set(tree) - before
# which planet each block belongs to: the tree it hangs in, not its place in the list
out.append("static const unsigned char EREKIR_BLOCK[] = {" + ", ".join(str(int(n in erekir)) for n in NAMES) + "};")
out.append("typedef struct { int cost[ITEM_COUNT], parent, sector; } ResearchDef;  // parent: a tool; -1: none")
out.append(f"static const ResearchDef RESEARCH[{len(NAMES)}] = {{")
for n in NAMES:
    parent, node = tree[n]
    while parent and parent not in NAMES:            # skip blocks the port does not have
        parent = tree[parent][0]
    need = [SECTORS.index(o["preset"]) for o in node["objectives"]
            if o["class"] == "SectorComplete" and o["preset"] in SECTORS]
    out.append(f'    {{{amounts(node["requirements"])}, {NAMES.index(parent) if parent else -1}, '
               f'{need[0] if need else -1}}},  // {n}')
out.append("};")
# the heavier turrets: what they burn and fire
def cooling(n):
    use = next((c["amount"] for c in blocks[n]["consumers"] if c["class"] in ("ConsumeCoolant", "ConsumeLiquid")), 0)
    return use, use * blocks[n].get("coolantMultiplier", 1) * 0.4
for key, name in (("SWARMER", "swarmer"), ("CYCLONE", "cyclone"), ("SPECTRE", "spectre"), ("MELTDOWN", "meltdown"), ("FORESHADOW", "foreshadow")):
    use, more = cooling(name)
    out.append(f"#define {key}_COOLANT ((float){use:.7f})")
    out.append(f"#define {key}_COOLING ((float){more:.6f})")
for key, name in (("WAVE", "wave"), ("TSUNAMI", "tsunami"), ("PARALLAX", "parallax"), ("SEGMENT", "segment"), ("SWARMER", "swarmer"),
                  ("CYCLONE", "cyclone"), ("SPECTRE", "spectre"), ("MELTDOWN", "meltdown"), ("FORESHADOW", "foreshadow")):
    b = blocks[name]
    out.append(f"#define {key}_RANGE ((float){b['range'] / 8:g})")
    out.append(f"#define {key}_RELOAD {round(b.get('reload') or 1)}")
    if "maxAmmo" in b: out.append(f"#define {key}_MAX_AMMO {b['maxAmmo']}")
for key, name in (("PARALLAX", "parallax"), ("SEGMENT", "segment"), ("MELTDOWN", "meltdown"), ("FORESHADOW", "foreshadow")):
    out.append(f"#define {key}_POWER ((float){power_use(blocks[name]):g})")
out.append(f"#define PARALLAX_DAMAGE ((float){blocks['parallax']['damage']:g})")
out.append(f"#define SEGMENT_DAMAGE ((float){blocks['segment']['bulletDamage']:g})")
out.append(f"#define MELTDOWN_DAMAGE ((float){blocks['meltdown']['shootType']['damage']:g})")
out.append(f"#define MELTDOWN_DURATION {int(blocks['meltdown']['shootDuration'])}")
out.append(f"#define FORESHADOW_DAMAGE ((float){dict(blocks['foreshadow']['ammoTypes'])['surge-alloy']['damage']:g})")
out.append(f"#define FORESHADOW_AMMO_PER_SHOT {blocks['foreshadow']['ammoPerShot']}")
out.append(f"#define SWARMER_SHOTS {blocks['swarmer']['shoot']['shots']}")
# item, units per item, ticks between shots, speed, direct and splash damage, radius, homing, fragments and their damage, pierced
out.append("typedef struct { int item, multiplier, reload; float speed, damage, splash, radius, homing; int frags; float fragDamage; int pierce; } ShellDef;")
for name, items in (("swarmer", ("blast-compound", "pyratite", "surge-alloy")), ("cyclone", ("metaglass", "blast-compound", "plastanium", "surge-alloy")),
                    ("spectre", ("graphite", "thorium", "pyratite"))):
    types, key = dict(blocks[name]["ammoTypes"]), name.upper()
    out.append(f"#define {key}_AMMOS {len(items)}")
    out.append(f"static const ShellDef {key}_AMMO[{len(items)}] = {{")
    for item in items:
        a = types[item]
        frags = a.get("fragBullets", 0) if a.get("fragBullet") else 0
        out.append(f"    {{ITEM_{ident(item)}, {int(a['ammoMultiplier'])}, {max(1, round(blocks[name]['reload'] / a.get('reloadMultiplier', 1)))}, "
                   f"(float){a['speed'] / 8:g}, (float){a['damage']:g}, (float){max(a.get('splashDamage', 0), 0):g}, "
                   f"(float){max(a.get('splashDamageRadius', 0), 0) / 8:g}, (float){a.get('homingPower', 0):g}, "
                   f"{frags}, (float){(a.get('fragBullet') or {}).get('damage', 0) if frags else 0:g}, {max(a.get('pierceCap', 1), 1)}}},")
    out.append("};")
# walls with a trick, mines and projectors
sw, ph, mine = blocks["surge-wall"], blocks["phase-wall"], blocks["shock-mine"]
out.append(f"#define SURGE_LIGHTNING_CHANCE ((float){sw['lightningChance']:g})")
out.append(f"#define SURGE_LIGHTNING_DAMAGE ((float){sw['lightningDamage']:g})")
out.append(f"#define PHASE_DEFLECT ((float){ph['chanceDeflect']:g})")
out.append(f"#define MINE_DAMAGE ((float){mine['damage'] * mine['tendrils']:g})")
out.append(f"#define MINE_COOLDOWN {int(mine['cooldown'])}")
for key, name in (("MENDPRO", "mend-projector"), ("OVERDRIVE", "overdrive-projector"), ("DOME", "overdrive-dome")):
    b = blocks[name]
    out.append(f"#define {key}_RANGE ((float){b['range'] / 8:g})")
    out.append(f"#define {key}_POWER ((float){power_use(b):g})")
    if "speedBoost" in b:
        out.append(f"#define {key}_BOOST {round(b['speedBoost'] * 100 - 100)}     // percent")
        out.append(f"#define {key}_PHASE {round(b['speedBoostPhase'] * 100)}")
        out.append(f"#define {key}_USE {int(b['useTime'])}")
mp = blocks["mend-projector"]
out.append(f"#define MENDPRO_RELOAD {int(mp['reload'])}")
out.append(f"#define MENDPRO_HEAL ((float){mp['healPercent'] / 100:g})")
out.append(f"#define MENDPRO_USE {int(mp['useTime'])}")
fp = blocks["force-projector"]
out.append(f"#define FORCE_RADIUS ((float){fp['radius'] / 8:g})")
out.append(f"#define FORCE_HEALTH ((float){fp['shieldHealth']:g})")
out.append(f"#define FORCE_POWER ((float){power_use(fp):g})")
for key, name in (("POINT", "repair-point"), ("REPAIRTURRET", "repair-turret")):
    b = blocks[name]
    out.append(f"#define {key}_RANGE ((float){b['repairRadius'] / 8:g})")
    out.append(f"#define {key}_SPEED ((float){b['repairSpeed']:g})")
    out.append(f"#define {key}_POWER ((float){b['powerUse']:g})")
# factories with several inputs, or a liquid
for key, name in (("WAVE", "wave"), ("TSUNAMI", "tsunami")):
    out.append(f"#define {key}_LIQUID ((float){blocks[name]['liquidCapacity']:g})")
FLUIDS = {"water": "FLUID_WATER", "oil": "FLUID_OIL", "slag": "FLUID_SLAG", "cryofluid": "FLUID_CRYO", "hydrogen": "FLUID_HYDROGEN",
          "ozone": "FLUID_OZONE", "cyanogen": "FLUID_CYANOGEN", "nitrogen": "FLUID_NITROGEN", "arkycite": "FLUID_ARKYCITE"}
RECIPES = ["plastanium-compressor", "surge-smelter", "phase-weaver", "oil-extractor", "pyratite-mixer", "blast-mixer", "cultivator",
           "spore-press", "coal-centrifuge", "multi-press", "silicon-crucible", "pulverizer", "melter", "separator", "disassembler",
           "cryofluid-mixer", "water-extractor", "silicon-arc-furnace", "vent-condenser", "electrolyzer",
           "reinforced-pump", "oxidation-chamber", "electric-heater", "slag-heater", "phase-heater", "carbide-crucible",
           "surge-crucible", "phase-synthesizer", "atmospheric-concentrator", "cyanogen-synthesizer"]
out.append("typedef struct { int in[4], need[4]; int fluid; float use, power; int ticks, out, count, made; float rate, hold;")
out.append("                 int results, result[4], weight[4], heat, gives, extra; float extra_rate; } Recipe;")
out.append(f"static const Recipe RECIPES[{len(RECIPES)}] = {{")
for n in RECIPES:
    b = blocks[n]
    cons = {c["class"]: c for c in b.get("consumers", []) if not c.get("optional")}
    stacks = cons.get("ConsumeItems", {}).get("items", [])
    pairs = [(f"ITEM_{ident(s['item'])}", s["amount"]) for s in stacks] + [("ITEM_NONE", 0)] * 4
    liquid = cons.get("ConsumeLiquid")
    made = b.get("outputLiquid") or (b.get("outputLiquids") or [None])[0]
    if n == "electrolyzer": made = None
    rate, fluid = (made["amount"], FLUIDS[made["liquid"]]) if made else (0, "FLUID_NONE")
    if n == "electrolyzer":                             # the ozone has no use here and is let go
        out_of = next(x for x in b["outputLiquids"] if x["liquid"] == "hydrogen")
        rate, fluid = out_of["amount"], "FLUID_HYDROGEN"
    extra, extra_rate = "FLUID_NONE", 0                   # a second gas out: the electrolyzer's ozone
    if n == "electrolyzer":
        extra, extra_rate = "FLUID_OZONE", next(x for x in b["outputLiquids"] if x["liquid"] == "ozone")["amount"]
    if n == "reinforced-pump": rate, fluid = b["pumpAmount"], "FLUID_WATER"      # or what it stands on
    heat = int(b.get("heatRequirement") or 0)
    gives = int(b.get("heatOutput") or 0)
    if n == "oil-extractor": rate, fluid = b["pumpAmount"], "FLUID_OIL"
    if n == "water-extractor": rate, fluid = b["pumpAmount"], "FLUID_WATER"
    item = b.get("outputItem")
    results = b.get("results") or []
    mix = [(f"ITEM_{ident(r['item'])}", r["amount"]) for r in results] + [("ITEM_NONE", 0)] * 4
    ticks = int(b.get("craftTime") or (60 if stacks else 0))
    out.append(f"    {{{{{', '.join(i for i, _ in pairs[:4])}}}, {{{', '.join(str(k) for _, k in pairs[:4])}}}, "
               f"{FLUIDS[liquid['liquid']] if liquid else 'FLUID_NONE'}, (float){liquid['amount'] if liquid else 0:g}, "
               f"(float){cons.get('ConsumePower', {}).get('usage', 0):g}, {ticks}, "
               f"{'ITEM_' + ident(item['item']) if item else 'ITEM_NONE'}, {item['amount'] if item else 0}, {fluid}, (float){rate:g}, "
               f"(float){b.get('liquidCapacity', 10):g}, {len(results)}, {{{', '.join(i for i, _ in mix[:4])}}}, "
               f"{{{', '.join(str(k) for _, k in mix[:4])}}}, {heat}, {gives}, {extra}, (float){extra_rate:g}}},    // {n}")
out.append("};")
out.append(f"static const signed char RECIPE_OF[{len(NAMES)}] = {{{', '.join(str(RECIPES.index(n) if n in RECIPES else -1) for n in NAMES)}}};")
# pumps, tanks, pipes and the far bridges
for key, name in (("RPUMP", "rotary-pump"), ("IPUMP", "impulse-pump")):
    b = blocks[name]
    out.append(f"#define {key}_RATE ((float){b['pumpAmount'] * b['size'] ** 2:g})")
    out.append(f"#define {key}_POWER ((float){power_use(b):g})")
for key, name in (("RPUMP", "rotary-pump"), ("IPUMP", "impulse-pump"), ("LCONTAINER", "liquid-container"), ("LTANK", "liquid-tank"),
                  ("PCONDUIT", "pulse-conduit"), ("PLCONDUIT", "plated-conduit"), ("PHCONDUIT", "phase-conduit")):
    out.append(f"#define {key}_LIQUID ((float){blocks[name]['liquidCapacity']:g})")
out.append(f"#define PHASE_RANGE {int(blocks['phase-conveyor']['range'])}")
out.append(f"#define PHASE_POWER ((float){power_use(blocks['phase-conveyor']):g})")
out.append(f"#define INCINERATOR_POWER ((float){power_use(blocks['incinerator']):g})")
# the blast drill and the larger power blocks
blast = blocks["blast-drill"]
out.append(f"#define BLASTDRILL_TIME {int(blast['drillTime'])}")
out.append(f"#define BLASTDRILL_WATER ((float){next(c['amount'] for c in blast['consumers'] if c['class'] == 'ConsumeLiquid'):g})")
out.append(f"#define BLASTDRILL_LIQUID ((float){blast['liquidCapacity']:g})")
for key, name in (("DIFF", "differential-generator"), ("RTG", "rtg-generator"), ("REACTOR", "thorium-reactor"), ("IMPACT", "impact-reactor")):
    b = blocks[name]
    out.append(f"#define {key}_POWER ((float){b['powerProduction']:g})")
    out.append(f"#define {key}_BURN {int(b['itemDuration'])}")
    out.append(f"#define {key}_COOLANT ((float){next((c['amount'] for c in b['consumers'] if c['class'] == 'ConsumeLiquid'), 0):g})")
    out.append(f"#define {key}_LIQUID ((float){b['liquidCapacity']:g})")
    out.append(f"#define {key}_ITEMS {int(b['itemCapacity'])}")
out.append(f"#define IMPACT_INPUT ((float){power_use(blocks['impact-reactor']):g})")
out.append(f"#define REACTOR_HEATING ((float){blocks['thorium-reactor']['heating']:g})")
out.append(f"#define BIGSOLAR_POWER ((float){blocks['solar-panel-large']['powerProduction']:g})")
out.append(f"#define SURGETOWER_RANGE ((float){blocks['surge-tower']['laserRange']:g})")
# Erekir: its transport, drills, power and first turret
bore, crusher, breach = blocks["plasma-bore"], blocks["cliff-crusher"], blocks["breach"]
out.append(f"#define BORE_RANGE {int(bore['range'])}")
out.append(f"#define BORE_TIME ((float){bore['drillTime']:g})")
out.append(f"#define BORE_POWER ((float){power_use(bore):g})")
out.append(f"#define CRUSHER_TIME ((float){crusher['drillTime']:g})")
out.append(f"#define CRUSHER_POWER ((float){power_use(crusher):g})")
out.append(f"#define CONDENSER_POWER ((float){blocks['turbine-condenser']['powerProduction']:g})     // per vent tile")
out.append(f"#define BEAM_RANGE ((float){blocks['beam-node']['range']:g})")
out.append(f"#define DUCT_BRIDGE_RANGE {int(blocks['duct-bridge']['range'])}")
out.append(f"#define BASTION_HEALTH {int(blocks['core-bastion']['health'])}")
out.append(f"#define BASTION_CAPACITY {int(blocks['core-bastion']['itemCapacity'])}")
out.append(f"#define PAYLOAD_TIME {int(blocks['reinforced-payload-conveyor']['moveTime'])}")
out.append(f"#define PAYDRIVER_RELOAD {int(blocks['payload-mass-driver']['reload'])}")
out.append(f"#define LPAYDRIVER_RELOAD {int(blocks['large-payload-mass-driver']['reload'])}")
for key, name in (("CONSTRUCTOR", "constructor"), ("LCONSTRUCTOR", "large-constructor")):
    out.append(f"#define {key}_SPEED ((float){blocks[name]['buildSpeed']:g})")
for key, name in (("DECONSTRUCTOR", "deconstructor"), ("SDECONSTRUCTOR", "small-deconstructor")):
    out.append(f"#define {key}_SPEED ((float){blocks[name]['deconstructSpeed']:g})")
for key, name in (("PAYDRIVER", "payload-mass-driver"), ("LPAYDRIVER", "large-payload-mass-driver"), ("CONSTRUCTOR", "constructor"),
                  ("LCONSTRUCTOR", "large-constructor"), ("DECONSTRUCTOR", "deconstructor"), ("SDECONSTRUCTOR", "small-deconstructor"),
                  ("LOADPAY", "payload-loader"), ("UNLOADPAY", "payload-unloader"), ("CARGOLOADER", "unit-cargo-loader")):
    out.append(f"#define {key}_POWER ((float){next((c.get('usage', 0) for c in blocks[name].get('consumers', []) if c['class'].startswith('ConsumePower')), 0) or 1:g})")
out.append(f"#define PAYLOAD_LOAD {int(blocks['payload-loader']['loadTime'])}")
out.append(f"#define PAYLOAD_HOLD {int(blocks['payload-loader']['itemCapacity'])}")
out.append(f"#define CARGOLOADER_CAPACITY {int(blocks['unit-cargo-loader']['itemCapacity'])}")
out.append(f"#define CARGOPOINT_CAPACITY {int(blocks['unit-cargo-unload-point']['itemCapacity'])}")
out.append("#define CARGO_LOAD 20")
out.append("#define CARGO_TIME 60")
out.append("#define CARGO_NITROGEN ((float)1.5)")
for key, name in (("CITADEL", "core-citadel"), ("ACROPOLIS", "core-acropolis")):
    out.append(f"#define {key}_HEALTH {int(blocks[name]['health'])}")
    out.append(f"#define {key}_CAPACITY {int(blocks[name]['itemCapacity'])}")
def use_of(name, liquid):
    for c in blocks[name]["consumers"]:
        if c["class"] == "ConsumeLiquid" and c["liquid"] == liquid: return c["amount"]
        for l in c.get("liquids", []):
            if l["liquid"] == liquid: return l["amount"]
    raise KeyError(name)
for key, name, liquid in (("UNITTOWER", "unit-repair-tower", "ozone"), ("REGEN", "regen-projector", "hydrogen"),
                          ("BUILDTOWER", "build-tower", "nitrogen"), ("SHOCKTOWER", "shockwave-tower", "cyanogen")):
    b = blocks[name]
    out.append(f"#define {key}_POWER ((float){next(c['usage'] for c in b['consumers'] if c['class'] == 'ConsumePower'):g})")
    out.append(f"#define {key}_USE ((float){use_of(name, liquid):.7f})")
    out.append(f"#define {key}_LIQUID ((float){b.get('liquidCapacity') or 20:g})")
out.append(f"#define UNITTOWER_RANGE ((float){blocks['unit-repair-tower']['range'] / 8:g})")
out.append(f"#define UNITTOWER_HEAL ((float){blocks['unit-repair-tower']['healAmount']:g})")
out.append(f"#define REGEN_RANGE {int(blocks['regen-projector']['range'])}")
out.append(f"#define REGEN_HEAL ((float){blocks['regen-projector']['healPercent'] / 100:.7f})")
out.append(f"#define BUILDTOWER_RANGE ((float){blocks['build-tower']['range'] / 8:g})")
out.append(f"#define BUILDTOWER_SPEED ((float){blocks['build-tower']['buildSpeed']:g})")
out.append(f"#define SHOCKTOWER_RANGE ((float){blocks['shockwave-tower']['range'] / 8:g})")
out.append(f"#define SHOCKTOWER_RELOAD {int(blocks['shockwave-tower']['reload'])}")
out.append(f"#define SHOCKTOWER_DAMAGE ((float){blocks['shockwave-tower']['bulletDamage']:g})")
out.append(f"#define BEAMTOWER_RANGE ((float){blocks['beam-tower']['range']:g})")
out.append(f"#define BEAMLINK_RANGE ((float){blocks['beam-link']['laserRange'] / 8:g})")
out.append(f"#define BREACH_RELOAD {int(breach['reload'])}")
out.append(f"#define BREACH_RANGE ((float){breach['range'] / 8:g})")
out.append(f"#define BREACH_MAX_AMMO {int(breach.get('maxAmmo') or 30)}")
types = dict(breach["ammoTypes"])
out.append("#define BREACH_AMMOS 2")
out.append("static const AmmoDef BREACH_AMMO[2] = {")
for item in ("beryllium", "tungsten"):
    a = types[item]
    out.append(f"    {{ITEM_{ident(item)}, {int(a['ammoMultiplier'])}, {round(breach['reload'] / a.get('reloadMultiplier', 1))}, "
               f"(float){a['speed'] / 8:g}, (float){a['damage']:g}, 0, (float){a.get('rangeChange', 0) / 8:g}, 0}},")
out.append("};")
impact, diffuse = blocks["impact-drill"], blocks["diffuse"]
def liquid_use(b, name):
    for c in b["consumers"]:
        if c.get("optional"): continue
        if c["class"] == "ConsumeLiquid" and c["liquid"] == name: return c["amount"]
        for l in c.get("liquids", []):
            if l["liquid"] == name: return l["amount"]
    return 0
for key, name in (("LBORE", "large-plasma-bore"), ("LCRUSHER", "large-cliff-crusher"), ("ERUPTION", "eruption-drill")):
    b = blocks[name]
    out.append(f"#define {key}_TIME ((float){b['drillTime']:g})")
    out.append(f"#define {key}_POWER ((float){power_use(b):g})")
    out.append(f"#define {key}_HYDROGEN ((float){liquid_use(b, 'hydrogen'):.7f})")
    out.append(f"#define {key}_LIQUID ((float){b['liquidCapacity']:g})")
out.append(f"#define LBORE_RANGE {int(blocks['large-plasma-bore']['range'])}")
out.append(f"#define ERUPTION_CAPACITY {int(blocks['eruption-drill']['itemCapacity'])}")
# the generators: two liquids at most, power for them, and what a reactor gives besides
out.append("typedef struct { int fluid[2]; float use[2], power; int item, item_ticks, heat, gives, made; float made_rate, hold; } GenDef;")
FLUID = {"ozone": "FLUID_OZONE", "arkycite": "FLUID_ARKYCITE", "slag": "FLUID_SLAG", "cyanogen": "FLUID_CYANOGEN", "water": "FLUID_WATER"}
out.append("static const GenDef GENDEFS[4] = {")
for name, first, second, heat in (("chemical-combustion-chamber", "ozone", "arkycite", 0), ("pyrolysis-generator", "slag", "arkycite", 0),
                                  ("flux-reactor", "cyanogen", None, 150), ("neoplasia-reactor", "arkycite", "water", 0)):
    b = blocks[name]
    neo, made = name == "neoplasia-reactor", b.get("outputLiquid") or {}
    water = made.get("liquid") == "water"
    out.append(f"    {{{{{FLUID[first]}, {FLUID[second] if second else 'FLUID_NONE'}}}, {{(float){liquid_use(b, first):.7f}, (float){liquid_use(b, second) if second else 0:.7f}}}, "
               f"(float){b['powerProduction']:g}, {'ITEM_PHASE' if neo else 'ITEM_NONE'}, {int(b['itemDuration']) if neo else 0}, {heat}, {60 if neo else 0}, "
               f"{'FLUID_WATER' if water else 'FLUID_NONE'}, (float){made.get('amount', 0) if water else 0:.7f}, (float){b['liquidCapacity']:g}}},    // {name}")
out.append("};")
out.append(f"#define IMPACTDRILL_TIME ((float){impact['drillTime']:g})")
out.append(f"#define IMPACTDRILL_CAPACITY {int(impact['itemCapacity'])}")
out.append(f"#define IMPACTDRILL_POWER ((float){power_use(impact):g})")
out.append(f"#define IMPACTDRILL_WATER ((float){next(c['amount'] for c in impact['consumers'] if c['class'] == 'ConsumeLiquid'):g})")
out.append(f"#define IMPACTDRILL_LIQUID ((float){impact['liquidCapacity']:g})")
out.append(f"#define RCONDUIT_LIQUID ((float){blocks['reinforced-conduit']['liquidCapacity']:g})")
out.append(f"#define DIFFUSE_RELOAD {int(diffuse['reload'])}")
out.append(f"#define DIFFUSE_RANGE ((float){diffuse['range'] / 8:g})")
out.append(f"#define DIFFUSE_MAX_AMMO {int(diffuse.get('maxAmmo') or 30)}")
out.append(f"#define DIFFUSE_SHOTS {int(diffuse['shoot']['shots'])}")
out.append(f"#define DIFFUSE_SPREAD ((float){math.radians(diffuse['shoot']['spread']):.5f})")
types = dict(diffuse["ammoTypes"])
out.append("#define DIFFUSE_AMMOS 2")
out.append("static const AmmoDef DIFFUSE_AMMO[2] = {")
for item in ("graphite", "silicon"):
    a = types[item]
    out.append(f"    {{ITEM_{ident(item)}, {max(1, int(a['ammoMultiplier']))}, {round(diffuse['reload'] / a.get('reloadMultiplier', 1))}, "
               f"(float){a['speed'] / 8:g}, (float){a['damage']:g}, 0, (float){a.get('rangeChange', 0) / 8:g}, 0}},")
out.append("};")
# Erekir's heavier turrets, one row each in the order of their tools
ER = ["sublimate", "titan", "disperse", "afflict", "lustre", "scathe", "smite", "malign"]
units_all = {u["name"]: u for u in json.load(z.open("unit.json")) if u}
out.append("typedef struct { int size, reload, shots, per_shot, max_ammo, heat, air, ground, beam, liquid_ammo, fluid, ammos, foe;")
out.append("                 float range, power, use, hold; AmmoDef ammo[4]; float splash[4], frag[4]; int frags[4], pierce[4]; } ErTurret;")
out.append(f"#define ER_TURRETS {len(ER)}")
out.append("static const ErTurret ER_TURRET[ER_TURRETS] = {")
for n in ER:
    b = blocks[n]
    cons = {c["class"]: c for c in b.get("consumers", []) if not c.get("optional") and not c.get("booster")}
    liquid = next((c for c in b.get("consumers", []) if c["class"] == "ConsumeLiquid"), None)    # the first is what it needs
    liquid_ammo = "ConsumeLiquidFilter" in cons
    types = b.get("ammoTypes") or [["", b.get("shootType")]]
    rows, splash, frag, frags, pierce = [], [], [], [], []
    for key, a in types[:4]:
        damage, blast, radius, speed = a.get("damage") or 0, max(a.get("splashDamage") or 0, 0), max(a.get("splashDamageRadius") or 0, 0), a.get("speed") or 0
        if a.get("spawnUnit"):                                  # a missile: what it does is in its warhead
            u = units_all[a["spawnUnit"] if isinstance(a["spawnUnit"], str) else a["spawnUnit"]["name"]]
            warhead = max((w.get("bullet") or {} for w in u["weapons"]), key=lambda x: x.get("splashDamage") or 0)
            blast, radius, speed = warhead["splashDamage"], warhead["splashDamageRadius"], u["speed"]
        item = "0" if not key else f"FLUID_{ident(key)}" if liquid_ammo else f"ITEM_{ident(key)}"
        rows.append(f"{{{item}, {max(1, int(a.get('ammoMultiplier') or 1))}, {max(1, round(b['reload'] / (a.get('reloadMultiplier') or 1)))}, "
                    f"(float){speed / 8:g}, (float){damage:g}, (float){radius / 8:g}, (float){(a.get('rangeChange') or 0) / 8:g}, 0}}")
        child = a.get("fragBullet") or {}
        hurt = (child.get("damage") or 0) + max(child.get("splashDamage") or 0, 0)
        splash.append(f"(float){blast:g}"); frag.append(f"(float){hurt:g}")
        frags.append(str(int(a.get("fragBullets") or 0) if hurt else 0)); pierce.append(str(max(1, int(a.get("pierceCap") or 1))))
    beam = int(bool(types[0][1].get("continuous")) or types[0][1]["class"] in ("ContinuousFlameBulletType", "PointLaserBulletType"))
    out.append(f"    {{{b['size']}, {max(1, round(b['reload']))}, {int((b.get('shoot') or {}).get('shots') or 1)}, {int(b.get('ammoPerShot') or 1)}, "
               f"{int(b.get('maxAmmo') or 30)}, {int(max(b.get('heatRequirement') or 0, 0))}, {int(bool(b.get('targetAir', True)))}, "
               f"{int(bool(b.get('targetGround', True)))}, {beam}, {int(liquid_ammo)}, "
               f"{FLUIDS[liquid['liquid']] if liquid else 'FLUID_NONE'}, {len(rows)}, {TURRET_NAMES.index(n)}, "
               f"(float){b['range'] / 8:g}, (float){cons.get('ConsumePower', {}).get('usage', 0):g}, "
               f"(float){liquid['amount'] if liquid else cons.get('ConsumeLiquidFilter', {}).get('amount', 0):g}, "
               f"(float){b.get('liquidCapacity') or 20:g}, {{{', '.join(rows)}}}, {{{', '.join(splash)}}}, {{{', '.join(frag)}}}, "
               f"{{{', '.join(frags)}}}, {{{', '.join(pierce)}}}}},    // {n}")
out.append("};")
# the names and figures logic asks about
def quoted(names): return "{" + ", ".join(f'"{n}"' if n else "0" for n in names) + "}"
out.append("static const char *const LOGIC_ITEM_NAMES[ITEM_COUNT] = " + quoted([None] + ITEMS) + ";")
out.append("static const char *const LOGIC_UNIT_NAMES[UNIT_TYPES] = " + quoted(UNIT_NAMES) + ";")
out.append("static const struct { int items, tier; float mine, build; } LOGIC_UNITS[UNIT_TYPES] = {" + ", ".join(
    f"{{{int(units[n].get('itemCapacity') or 0)}, {int(units[n].get('mineTier', -1))}, (float){float(units[n].get('mineSpeed') or 0):g}, "
    f"(float){max(float(units[n].get('buildSpeed', -1)), 0):g}}}" for n in UNIT_NAMES) + "};")
(root / "source/blocks_gen.h").write_text("\n".join(out) + "\n")
print("\n".join(out))
