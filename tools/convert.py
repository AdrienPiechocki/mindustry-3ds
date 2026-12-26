#!/usr/bin/env python3
"""Convert a Mindustry sector map and the sprites it uses into 3DS assets.
Usage: convert.py <Mindustry checkout> <project dir> <map name>...
"""
import zlib
import json, re, zipfile
import struct, sys
from pathlib import Path
from PIL import Image, ImageChops
import msav, supply

repo, out, names = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
TILE = 16
ITEMS = ["copper", "lead", "sand", "coal", "scrap", "graphite", "metaglass", "silicon", "titanium", "thorium", "plastanium", "phase-fabric", "surge-alloy", "pyratite", "blast-compound", "spore-pod", "beryllium", "tungsten", "oxide", "carbide"]      # ids 1..13

files = {p.stem: p for p in (repo / "core/assets-raw/sprites").rglob("*.png")}

def variants(base):
    found = [f"{base}{k}" for k in range(1, 10) if f"{base}{k}" in files]
    return found or [k for k in (base, f"{base}-0-0", f"{base}-preview", f"{base}-top-0", f"{base}-mid-5", "metal-tiles-1" if base.startswith("metal-tiles") else base) if k in files][:1]

images, index, missing = [], {}, set()

def sprite(key):
    if key not in index:
        im = Image.open(files[key]).convert("RGBA")
        if key.startswith("conduit-bottom"):           # white in the files: the game tints it dark
            im = ImageChops.multiply(im, Image.new("RGBA", im.size, (0x56, 0x56, 0x56, 255)))
        size = (8, 8) if key.startswith("item-") else (max(1, im.width // 2), max(1, im.height // 2))   # 32 px tiles -> 16 px
        images.append(im.resize(size, Image.LANCZOS))
        index[key] = len(images) - 1
    return index[key]

def pick(base, x, y):
    v = variants(base)
    if not v:
        if base != "air": missing.add(base)
        return -1
    mixed = (x * 73856093 ^ y * 19349663) & 0xffffffff     # the game picks a variant at random for each tile
    mixed = ((mixed ^ mixed >> 13) * 0x5bd1e995) & 0xffffffff
    return sprite(v[(mixed ^ mixed >> 15) % len(v)])

def wall_of(under, ore):
    """A natural wall, darkened to stand out from the ground, with the ore in it on top."""
    key = f"wall:{under}:{ore}"
    if key not in index:
        im = images[under]
        shade = Image.eval(im.convert("RGB"), lambda v: v * 11 // 20).convert("RGBA")
        shade.putalpha(im.getchannel("A"))
        if ore >= 0: shade.alpha_composite(images[ore])
        index[key] = len(images)
        images.append(shade)
    return index[key]

def family(b):
    """What a transport block carries, when its shape follows its neighbours."""
    if b in ("conveyor", "titanium-conveyor", "armored-conveyor", "plastanium-conveyor", "duct", "armored-duct"): return "items"
    return "liquid" if b in ("conduit", "pulse-conduit", "plated-conduit", "reinforced-conduit") else None

def gives(name, what):
    """Whether a block that is not a belt or a pipe hands this out."""
    b = BLOCKS.get(name)
    if not b or family(name): return False
    if what == "liquid": return bool(b.get("outputsLiquid"))
    return (bool(b.get("outputItems")) or b.get("class") in ("Drill", "BurstDrill", "BeamDrill", "WallCrafter")
            or any(word in name for word in ("router", "junction", "bridge", "unloader", "sorter", "overflow", "underflow", "distributor")))

_cover = [None, None]
def covering(block, w, h):
    """Every tile a building stands on, whose map only names its centre."""
    if _cover[0] is not block:
        tiles = {}
        for i, name in enumerate(block):
            if name not in BLOCKS or name == "air": continue
            size = BLOCKS[name].get("size", 1)
            for dy in range(size):
                for dx in range(size):
                    x, y = i % w - (size - 1) // 2 + dx, i // w - (size - 1) // 2 + dy
                    if 0 <= x < w and 0 <= y < h: tiles[y * w + x] = name
        _cover[:] = [block, tiles]
    return _cover[1]

def turned(i, block, raws, w, h):
    """The belt, duct or pipe at tile i, shaped like the game's and facing its way."""
    b = block[i]
    facing = lambda j: (4 - (raws[j][5] & 0x7f)) % 4 if j in raws else 0       # screen: east, south, west, north
    d = facing(i)
    def feeds(side):
        dx, dy = ((1, 0), (0, -1), (-1, 0), (0, 1))[side]                      # the map's y points up
        x, y = i % w + dx, i // w + dy
        j = y * w + x
        if not (0 <= x < w and 0 <= y < h): return False
        if family(block[j]) == family(b): return facing(j) == (side + 2) % 4
        return gives(covering(block, w, h).get(j), family(b))           # a machine beside it
    back, right, left = feeds((d + 2) % 4), feeds((d + 1) % 4), feeds((d + 3) % 4)
    shape, flip = ((3, False) if back and right and left else (4, False) if right and left else (2, False) if right and back
                   else (2, True) if left and back else (1, True) if right else (1, False) if left else (0, False))
    key = f"belt:{b}:{shape}:{flip}:{d}"
    if key not in index:
        if family(b) == "liquid":
            under = f"{b}-bottom-{shape}" if f"{b}-bottom-{shape}" in files else f"conduit-bottom-{shape}"
            pale = images[sprite(under)]                                       # white in the art: tinted by the game
            im = Image.eval(pale.convert("RGB"), lambda v: v * 0x56 // 255).convert("RGBA")   # dark when empty
            im.putalpha(pale.getchannel("A"))
            top = f"{b}-top-{shape}" if f"{b}-top-{shape}" in files else f"conduit-top-{shape}"
            im.alpha_composite(images[sprite(top)])
        elif "duct" in b:
            im = images[sprite(f"duct-bottom-{shape}")].copy()
            im.alpha_composite(images[sprite(f"{b}-top-{shape}")])
        else:
            name = f"{b}-{shape}-0" if b != "plastanium-conveyor" else f"{b}-{shape if shape < 3 else 0}"
            im = images[sprite(name)]
        if flip: im = im.transpose(Image.FLIP_TOP_BOTTOM)
        index[key] = len(images)
        images.append(im.rotate(-90 * d))
    return index[key]

def flipped(key):
    sprite(key)
    images.append(images[index[key]].transpose(Image.FLIP_TOP_BOTTOM))
    return len(images) - 1

# shapes 0..4 as in the game, then shapes 1 and 2 mirrored; 4 animation frames each
belts = [sprite(f"conveyor-{t}-{k}") for t in range(5) for k in range(4)]
belts += [flipped(f"conveyor-{t}-{k}") for t in (1, 2) for k in range(4)]
titanium = [sprite(f"titanium-conveyor-{t}-{k}") for t in range(5) for k in range(4)]
titanium += [flipped(f"titanium-conveyor-{t}-{k}") for t in (1, 2) for k in range(4)]

armored = [sprite(f"armored-conveyor-{t}-{k}") for t in range(5) for k in range(4)]
armored += [flipped(f"armored-conveyor-{t}-{k}") for t in (1, 2) for k in range(4)]

# the plastanium belt does not move: the same picture for every frame
stacked = [sprite(f"plastanium-conveyor-{t if t < 3 else 0}") for t in range(5) for k in range(4)]
stacked += [flipped(f"plastanium-conveyor-{t}") for t in (1, 2) for k in range(4)]

# the duct's shapes, without the items' run
ducts = [sprite(f"duct-top-{t}") for t in range(5) for k in range(4)] + [flipped(f"duct-top-{t}") for t in (1, 2) for k in range(4)]

# the picture of a block: some are only drawn in layers
def first(name):
    return next(k for k in (f"{name}-preview", name, f"{name}-bottom", f"{name}-0-0", f"{name}1", f"{name}-top-0") if k in files)

def stacked_art(under, over):                      # a block the game draws in layers
    key = f"{under}+{over}"
    if key not in index:
        im = images[sprite(under)].copy()
        im.alpha_composite(images[sprite(over)])
        index[key] = len(images)
        images.append(im)
    return index[key]

# the game's own icon font, for the category buttons
from PIL import ImageDraw, ImageFont
font = ImageFont.truetype(str(repo / "core/assets/fonts/icon.ttf"), 16)
def icon(code):
    im = Image.new("RGBA", (18, 18))
    ImageDraw.Draw(im).text((9, 9), chr(code), font=font, fill=(255, 255, 255, 255), anchor="mm")
    images.append(im)
    return len(images) - 1

def bolt():                                          # power: the font has no glyph for it
    im = Image.new("RGBA", (18, 18))
    ImageDraw.Draw(im).polygon([(11, 1), (4, 10), (8, 10), (6, 17), (14, 7), (10, 7)], fill=(255, 255, 255, 255))
    images.append(im)
    return len(images) - 1

gfx = out / "gfx"
for old in gfx.glob("*"): old.unlink()
for old in (out / "romfs").glob("*.bin"): old.unlink()
def logo():
    im = Image.open(repo / "core/assets/sprites/logo.png").convert("RGBA")
    images.append(im.resize((384, round(im.height * 384 / im.width)), Image.LANCZOS))
    return len(images) - 1

MORE_UNITS = ("poly", "mega", "quad", "oct", "quasar", "vela", "corvus", "antumbra", "eclipse", "scepter", "reign",
              "arkyid", "toxopid", "risso", "minke", "bryde", "sei", "omura", "retusa", "oxynoe", "cyerce", "aegires",
              "navanax", "mono", "stell", "elude", "merui", "avert", "locus", "cleroi", "precept", "anthicus", "obviate", "vanquish", "conquer", "quell", "disrupt", "tecta", "collaris")
ids = {"SPR_CORE": [sprite("core-shard")],
       "SPR_LOGO": [logo()],
       # campaign, custom game, load, editor, settings, about, quit
       "SPR_MENU": [icon(c) for c in (59433, 59431, 59513, 59492, 59516, 61737, 59487)],
       "SPR_CONVEYOR": belts,
       "SPR_DRILL": [sprite(k) for k in ("mechanical-drill", "mechanical-drill-rotator", "mechanical-drill-top")],
       "SPR_ITEM": [sprite(f"item-{k}") for k in ITEMS],
       "SPR_DUO": [sprite("block-1"), sprite("duo-preview")],
       "SPR_WALL": [sprite("copper-wall")],
       "SPR_ROUTER": [sprite("router")],
       "SPR_BIGWALL": [sprite("copper-wall-large")],
       "SPR_SCATTER": [sprite("block-2"), sprite("scatter-preview")],
       "SPR_SCORCH": [sprite("block-1"), sprite("scorch")],
       "SPR_PRESS": [sprite("graphite-press")],
       "SPR_PDRILL": [sprite(k) for k in ("pneumatic-drill", "pneumatic-drill-rotator", "pneumatic-drill-top")],
       "SPR_NODE": [sprite("power-node")],
       "SPR_GENERATOR": [sprite("combustion-generator")],
       "SPR_MENDER": [sprite("mender")],
       "SPR_PUMP": [sprite("mechanical-pump")],
       # conduit: shapes 0..4 like the conveyor, then 1 and 2 mirrored
       "SPR_PIPE": [sprite(f"conduit-top-{t}") for t in range(5)] + [flipped(f"conduit-top-{t}") for t in (1, 2)],
       "SPR_PIPE_BOTTOM": [sprite(f"conduit-bottom-{t}") for t in range(5)] + [flipped(f"conduit-bottom-{t}") for t in (1, 2)],
       "SPR_CONDUIT": [sprite("conduit-bottom-0"), sprite("conduit-top-0")],
       "SPR_LROUTER": [sprite("liquid-router-bottom"), sprite("liquid-router")],
       "SPR_LJUNCTION": [sprite("liquid-junction")],
       "SPR_STEAM": [sprite("steam-generator")],
       "SPR_KILN": [sprite("kiln")],
       "SPR_SMELTER": [sprite("silicon-smelter")],
       "SPR_HAIL": [sprite("block-1"), sprite("hail")],
       "SPR_SALVO": [sprite("block-2"), sprite("salvo-preview" if "salvo-preview" in files else "salvo")],
       "SPR_JUNCTION": [sprite("junction")],
       "SPR_FACTORY": [sprite("ground-factory")],
       "SPR_LDRILL": [sprite(k) for k in ("laser-drill", "laser-drill-rotator", "laser-drill-top")],
       "SPR_TIWALL": [sprite("titanium-wall")], "SPR_TIBIG": [sprite("titanium-wall-large")],
       "SPR_THWALL": [sprite("thorium-wall")], "SPR_THBIG": [sprite("thorium-wall-large")],
       "SPR_ARC": [sprite("block-1"), sprite("arc")], "SPR_LANCER": [sprite("block-2"), sprite("lancer")],
       "SPR_RIPPLE": [sprite("block-3"), sprite("ripple-preview" if "ripple-preview" in files else "ripple")],
       "SPR_FUSE": [sprite("block-3"), sprite("fuse-preview" if "fuse-preview" in files else "fuse")],
       "SPR_AIR": [sprite("air-factory")], "SPR_ADDITIVE": [sprite("additive-reconstructor")],
       "SPR_MULTI": [sprite("multiplicative-reconstructor")],
       "SPR_TICONVEYOR": titanium,
       **{f"SPR_{key}": [sprite(name)] for key, name in (
           ("BRIDGE", "bridge-conveyor"), ("SORTER", "sorter"), ("INVSORTER", "inverted-sorter"), ("OVERFLOW", "overflow-gate"),
           ("UNDERFLOW", "underflow-gate"), ("DISTRIBUTOR", "distributor"), ("CONTAINER", "container"), ("VAULT", "vault"),
           ("UNLOADER", "unloader"), ("BCONDUIT", "bridge-conduit"), ("BATTERY", "battery"), ("BIGBATTERY", "battery-large"),
           ("BIGNODE", "power-node-large"), ("SOLAR", "solar-panel"))},
       "SPR_WAVE": [sprite("block-2"), sprite("wave")],
       "SPR_TSUNAMI": [sprite("block-3"), sprite("tsunami")],
       "SPR_PARALLAX": [sprite("block-2"), sprite("parallax")],
       "SPR_SEGMENT": [sprite("block-2"), sprite("segment")],
       "SPR_SWARMER": [sprite("block-2"), sprite("swarmer")],
       "SPR_CYCLONE": [sprite("block-3"), sprite("cyclone-preview")],
       "SPR_SPECTRE": [sprite("block-4"), sprite("spectre")],
       "SPR_MELTDOWN": [sprite("block-4"), sprite("meltdown")],
       "SPR_FORESHADOW": [sprite("block-4"), sprite("foreshadow")],
       "SPR_MINE": [sprite("shock-mine")],
       "SPR_DOOR": [sprite("door"), sprite("door-open")],
       "SPR_BIGDOOR": [sprite("door-large"), sprite("door-large-open")],
       "SPR_SCWALL": [sprite("scrap-wall1")],
       "SPR_SCBIG": [sprite("scrap-wall-large1")],
       "SPR_PLWALL": [sprite("plastanium-wall")],
       "SPR_PLBIG": [sprite("plastanium-wall-large")],
       "SPR_SUWALL": [sprite("surge-wall")],
       "SPR_SUBIG": [sprite("surge-wall-large")],
       "SPR_PHWALL": [sprite("phase-wall")],
       "SPR_PHBIG": [sprite("phase-wall-large")],
       "SPR_MENDPRO": [sprite("mend-projector")],
       "SPR_OVERDRIVE": [sprite("overdrive-projector")],
       "SPR_DOME": [sprite("overdrive-dome")],
       "SPR_FORCE": [sprite("force-projector")],
       "SPR_REPAIR": [sprite("repair-point-base"), sprite("repair-point")],
       "SPR_REPAIRTURRET": [sprite("block-2"), sprite("repair-turret")],
       "SPR_EXTRACTOR": [sprite("oil-extractor")],
       "SPR_COMPRESSOR": [sprite("plastanium-compressor")],
       "SPR_SURGE": [sprite("surge-smelter")],
       "SPR_WEAVER": [sprite("phase-weaver")],
       "SPR_PYRATITE": [sprite(first("pyratite-mixer"))],
       "SPR_BLASTMIXER": [sprite(first("blast-mixer"))],
       "SPR_CULTIVATOR": [sprite(first("cultivator"))],
       "SPR_SPOREPRESS": [sprite(first("spore-press"))],
       "SPR_CENTRIFUGE": [sprite(first("coal-centrifuge"))],
       "SPR_MULTIPRESS": [sprite(first("multi-press"))],
       "SPR_CRUCIBLE": [sprite(first("silicon-crucible"))],
       "SPR_PULVERIZER": [sprite(first("pulverizer"))],
       "SPR_MELTER": [sprite(first("melter"))],
       "SPR_SEPARATOR": [sprite(first("separator"))],
       "SPR_DISASSEMBLER": [sprite(first("disassembler"))],
       "SPR_CRYOMIXER": [sprite(first("cryofluid-mixer"))],
       "SPR_INCINERATOR": [sprite(first("incinerator"))],
       "SPR_RPUMP": [sprite(first("rotary-pump"))],
       "SPR_IPUMP": [sprite(first("impulse-pump"))],
       "SPR_WEXTRACTOR": [sprite(first("water-extractor"))],
       "SPR_LCONTAINER": [stacked_art("liquid-container-bottom", "liquid-container")],
       "SPR_LTANK": [stacked_art("liquid-tank-bottom", "liquid-tank")],
       "SPR_PCONDUIT": [sprite(first("pulse-conduit"))],
       "SPR_PLCONDUIT": [sprite(first("plated-conduit"))],
       "SPR_PHCONDUIT": [sprite(first("phase-conduit"))],
       "SPR_BLASTDRILL": [sprite(first("blast-drill"))],
       "SPR_PHBRIDGE": [sprite(first("phase-conveyor"))],
       "SPR_ARMORED": [sprite(first("armored-conveyor"))],
       "SPR_DIFF": [sprite(first("differential-generator"))],
       "SPR_RTG": [sprite(first("rtg-generator"))],
       "SPR_REACTOR": [sprite(first("thorium-reactor"))],
       "SPR_IMPACT": [sprite(first("impact-reactor"))],
       "SPR_BIGSOLAR": [sprite(first("solar-panel-large"))],
       "SPR_SURGETOWER": [sprite(first("surge-tower"))],
       "SPR_SCHUGE": [sprite(first("scrap-wall-huge1"))],
       "SPR_SCGIANT": [sprite(first("scrap-wall-gigantic"))],
       "SPR_NAVAL": [sprite(first("naval-factory"))],
       "SPR_FOUNDATION": [sprite(first("core-foundation"))], "SPR_NUCLEUS": [sprite(first("core-nucleus"))],
       "SPR_ADVPAD": [sprite(first("advanced-launch-pad"))], "SPR_LANDPAD": [sprite(first("landing-pad"))],
       "SPR_ACCELERATOR": [sprite(first("interplanetary-accelerator"))], "SPR_MASSDRIVER": [sprite(first("mass-driver"))],
       "SPR_STACK": [sprite(first("plastanium-conveyor"))],
       "SPR_STACKBELT": stacked,
       "SPR_DUCT": [sprite("duct-top-0")], "SPR_DROUTER": [sprite(first("duct-router"))],
       "SPR_DBRIDGE": [sprite(first("duct-bridge"))], "SPR_DOVERFLOW": [sprite(first("overflow-duct"))],
       "SPR_BORE": [sprite(first("plasma-bore"))], "SPR_CRUSHER": [sprite(first("cliff-crusher"))],
       "SPR_CONDENSER": [sprite(first("turbine-condenser"))], "SPR_BEAMNODE": [sprite(first("beam-node"))],
       "SPR_BEWALL": [sprite(first("beryllium-wall"))], "SPR_BEBIG": [sprite(first("beryllium-wall-large"))],
       "SPR_BREACH": [sprite("reinforced-block-3"), sprite(first("breach"))], "SPR_ARCFURNACE": [sprite(first("silicon-arc-furnace"))],
       "SPR_TANKFAB": [sprite(first("tank-fabricator"))],
       "SPR_DUCTBELT": ducts,
       "SPR_RCONDUIT": [sprite("reinforced-conduit-top-0")], "SPR_VCONDENSER": [sprite(first("vent-condenser"))],
       "SPR_IMPACTDRILL": [sprite(first("impact-drill"))], "SPR_TUWALL": [sprite(first("tungsten-wall"))],
       "SPR_TUBIG": [sprite(first("tungsten-wall-large"))], "SPR_DIFFUSE": [sprite("reinforced-block-3"), sprite(first("diffuse"))],
       "SPR_SHIPFAB": [sprite(first("ship-fabricator"))],
       "SPR_MECHFAB": [sprite(first("mech-fabricator"))],
       "SPR_ERPUMP": [sprite(first('reinforced-pump'))],
       "SPR_OXIDATION": [sprite(first('oxidation-chamber'))],
       "SPR_EHEATER": [sprite(first('electric-heater'))],
       "SPR_SLAGHEATER": [sprite(first('slag-heater'))],
       "SPR_PHASEHEATER": [sprite(first('phase-heater'))],
       "SPR_HEATREDIRECTOR": [sprite(first('heat-redirector'))],
       "SPR_SMALLREDIRECTOR": [sprite(first('small-heat-redirector'))],
       "SPR_HEATROUTER": [sprite(first('heat-router'))],
       "SPR_CARBIDE": [sprite(first('carbide-crucible'))],
       "SPR_SURGECRUCIBLE": [sprite(first('surge-crucible'))],
       "SPR_PHASESYNTH": [sprite(first('phase-synthesizer'))],
       "SPR_CONCENTRATOR": [sprite(first('atmospheric-concentrator'))],
       "SPR_CYANOGEN": [sprite(first('cyanogen-synthesizer'))],
       "SPR_SUBLIMATE": [sprite("reinforced-block-3"), sprite(first("sublimate"))],
       "SPR_TITAN": [sprite("reinforced-block-4"), sprite(first("titan"))],
       "SPR_DISPERSE": [sprite("reinforced-block-4"), sprite(first("disperse"))],
       "SPR_AFFLICT": [sprite("reinforced-block-4"), sprite(first("afflict"))],
       "SPR_LUSTRE": [sprite("reinforced-block-4"), sprite(first("lustre"))],
       "SPR_SCATHE": [sprite("reinforced-block-4"), sprite(first("scathe"))],
       "SPR_SMITE": [sprite("reinforced-block-5"), sprite(first("smite"))],
       "SPR_MALIGN": [sprite("reinforced-block-5"), sprite(first("malign"))],
       "SPR_PRIMEREFAB": [sprite(first('prime-refabricator'))],
       "SPR_TANKASSEMBLER": [sprite(first('tank-assembler'))],
       "SPR_SHIPASSEMBLER": [sprite(first('ship-assembler'))],
       "SPR_MECHASSEMBLER": [sprite(first('mech-assembler'))],
       "SPR_ASMMODULE": [sprite(first('basic-assembler-module'))],
       "SPR_BLASTDOOR": [sprite(first('blast-door'))],
       "SPR_ERSUWALL": [sprite(first('reinforced-surge-wall'))],
       "SPR_ERSUBIG": [sprite(first('reinforced-surge-wall-large'))],
       "SPR_SHIELDWALL": [sprite(first('shielded-wall'))],
       "SPR_CAWALL": [sprite(first('carbide-wall'))],
       "SPR_CABIG": [sprite(first('carbide-wall-large'))],
       "SPR_ERLJUNCTION": [sprite(first('reinforced-liquid-junction'))],
       "SPR_ERBCONDUIT": [sprite(first('reinforced-bridge-conduit'))],
       "SPR_ERLROUTER": [stacked_art("reinforced-liquid-router-bottom", "reinforced-liquid-router")],
       "SPR_ERLCONTAINER": [stacked_art("reinforced-liquid-container-bottom", "reinforced-liquid-container")],
       "SPR_ERLTANK": [stacked_art("reinforced-liquid-tank-bottom", "reinforced-liquid-tank")],
       "SPR_ERCONTAINER": [sprite(first('reinforced-container'))],
       "SPR_ERVAULT": [sprite(first('reinforced-vault'))],
       "SPR_DUNLOADER": [sprite(first('duct-unloader'))],
       "SPR_SLAGINCINERATOR": [sprite(first('slag-incinerator'))],
       "SPR_ADUCT": [stacked_art('duct-bottom', 'armored-duct-top-0')],
       "SPR_SURGEBELT": [sprite(first("surge-conveyor"))],
       "SPR_SURGEROUTER": [sprite(first('surge-router'))],
       "SPR_DUNDERFLOW": [sprite(first('underflow-duct'))],
       "SPR_LBORE": [sprite(first('large-plasma-bore'))],
       "SPR_ERUPTION": [sprite(first('eruption-drill'))],
       "SPR_LCRUSHER": [sprite(first('large-cliff-crusher'))],
       "SPR_CHEMGEN": [sprite(first('chemical-combustion-chamber'))],
       "SPR_PYROGEN": [sprite(first('pyrolysis-generator'))],
       "SPR_FLUXGEN": [sprite(first('flux-reactor'))],
       "SPR_NEOGEN": [sprite(first('neoplasia-reactor'))],
       "SPR_BEAMTOWER": [sprite(first('beam-tower'))],
       "SPR_BEAMLINK": [sprite(first('beam-link'))],
       "SPR_UNITTOWER": [sprite(first('unit-repair-tower'))],
       "SPR_REGEN": [sprite(first('regen-projector'))],
       "SPR_BUILDTOWER": [sprite(first('build-tower'))],
       "SPR_SHOCKTOWER": [sprite(first('shockwave-tower'))],
       "SPR_CITADEL": [sprite(first('core-citadel'))],
       "SPR_ACROPOLIS": [sprite(first('core-acropolis'))],
       "SPR_PAYCONVEYOR": [stacked_art("reinforced-payload-conveyor", "reinforced-payload-conveyor-top")],
       "SPR_PAYROUTER": [stacked_art("reinforced-payload-router", "reinforced-payload-router-over")],
       "SPR_PAYDRIVER": [sprite(first('payload-mass-driver'))],
       "SPR_LPAYDRIVER": [sprite(first('large-payload-mass-driver'))],
       "SPR_LOADPAY": [sprite(first('payload-loader'))],
       "SPR_UNLOADPAY": [sprite(first('payload-unloader'))],
       "SPR_CONSTRUCTOR": [sprite(first('constructor'))],
       "SPR_LCONSTRUCTOR": [sprite(first('large-constructor'))],
       "SPR_SDECONSTRUCTOR": [sprite(first('small-deconstructor'))],
       "SPR_DECONSTRUCTOR": [sprite(first('deconstructor'))],
       "SPR_CARGOLOADER": [sprite(first('unit-cargo-loader'))],
       "SPR_CARGOPOINT": [sprite(first('unit-cargo-unload-point'))],
       "SPR_THERMAL": [sprite(first('thermal-generator'))],
       "SPR_DIODE": [stacked_art("diode", "diode-arrow")],
       "SPR_RADAR": [stacked_art("radar-base", "radar")],
       "SPR_MESSAGE": [sprite(first("message"))],
       "SPR_SWITCH": [sprite("switch")],
       "SPR_SWITCHON": [stacked_art("switch", "switch-on")],
       "SPR_MICRO": [sprite(first("micro-processor"))],
       "SPR_LOGIC": [sprite(first("logic-processor"))],
       "SPR_HYPER": [sprite(first("hyper-processor"))],
       "SPR_MEMCELL": [sprite(first("memory-cell"))],
       "SPR_MEMBANK": [sprite(first("memory-bank"))],
       "SPR_DISPLAY": [sprite(first("logic-display"))],
       "SPR_BIGDISPLAY": [sprite(first("large-logic-display"))],
       "SPR_RMESSAGE": [sprite(first("reinforced-message"))],
       "SPR_ELECTROLYZER": [stacked_art("electrolyzer-bottom", "electrolyzer")],
       "SPR_TANKREFAB": [stacked_art("tank-refabricator", "tank-refabricator-top")],
       "SPR_MECHREFAB": [stacked_art("mech-refabricator", "mech-refabricator-top")],
       "SPR_SHIPREFAB": [stacked_art("ship-refabricator", "ship-refabricator-top")],
       "SPR_RPIPE": [sprite(f"reinforced-conduit-top-{t}") for t in range(5)] + [flipped(f"reinforced-conduit-top-{t}") for t in (1, 2)],
       "SPR_EXPONENTIAL": [sprite(first("exponential-reconstructor"))],
       "SPR_TETRATIVE": [sprite(first("tetrative-reconstructor"))],
       "SPR_PPIPE": [sprite(f"pulse-conduit-top-{t}") for t in range(5)] + [flipped(f"pulse-conduit-top-{t}") for t in (1, 2)],
       "SPR_PLPIPE": [sprite(f"plated-conduit-top-{t}") for t in range(5)] + [flipped(f"plated-conduit-top-{t}") for t in (1, 2)],
       "SPR_ARMORBELT": armored,
       "SPR_BASE": [sprite(f"block-{k}") for k in (1, 2, 3, 4)],
       "SPR_UNIT": [sprite(k) for k in ("dagger", "mace", "flare", "crawler", "zenith", "nova", "atrax", "spiroct", "fortress", "horizon", "pulsar") + MORE_UNITS],
       "SPR_LEGS": [sprite(f"{n}-base" if f"{n}-base" in files else n) for n in
                    ("dagger", "mace", "flare", "crawler", "zenith", "nova", "atrax", "spiroct", "fortress", "horizon", "pulsar") + MORE_UNITS],
       "SPR_ALPHA": [sprite("alpha")],
       # turret, production, distribution, liquid, power, defense, crafting, units, effect, logic
       "SPR_CATEGORY": [bolt() if c is None else icon(c) for c in (59505, 59486, 59412, 59484, None, 59469, 59440, 59501, 59475, 59406)],
       "SPR_ICON": [icon(c) for c in (59433, 59398, 59427, 59509)]}           # play, pause, rotate

TURRETS = re.findall(r'"([\w-]+)"', re.search(r"TURRET_NAMES = \[(.*?)\]", (out / "tools/gen_blocks.py").read_text(), re.S).group(1))
BLOCKS = {b["name"]: b for b in json.load(zipfile.ZipFile(out / "data/content-160.9.zip").open("block.json")) if b}

# A floor spills onto the neighbouring floors of a lower rank: liquids first, then by the game's block ids.
# Floors of one blend group share a rank and have no border between them.
def rank_key(group): return (0 if BLOCKS[group].get("isLiquid") else 1, BLOCKS[group]["id"])
GROUPS = sorted({x.get("blendGroup", n) for n, x in BLOCKS.items() if "blendGroup" in x}, key=rank_key)
assert len(GROUPS) < 255

def floor_rank(name):
    group = BLOCKS.get(name, {}).get("blendGroup")
    return GROUPS.index(group) + 1 if group in GROUPS else 0

edge_pieces = {}
def pieces(rank):
    """The eight sprites a floor group draws on its neighbours, by where it lies from them (screen rows)."""
    if rank not in edge_pieces:
        name = GROUPS[rank - 1]
        v = variants(name)
        if not v or not BLOCKS[name].get("drawEdgeOut", True): edge_pieces[rank] = [-1] * 8
        else:
            if f"{name}-edge" in files: sheet = Image.open(files[f"{name}-edge"]).convert("RGBA")
            else:                                            # the floor's picture cut out by the common stencil
                stencil = Image.open(files.get(f"{name}-edge-stencil", files["edge-stencil"])).convert("RGBA")
                base = Image.open(files[v[0]]).convert("RGBA")
                tiled = Image.new("RGBA", stencil.size)
                for y in range(0, stencil.height, base.height):
                    for x in range(0, stencil.width, base.width): tiled.paste(base, (x, y))
                sheet = ImageChops.multiply(stencil, tiled)
            side, out8 = sheet.width // 3, []
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    if not dx and not dy: continue
                    col, row = 1 - dx, 1 - dy
                    part = sheet.crop((col * side, row * side, (col + 1) * side, (row + 1) * side)).resize((TILE, TILE), Image.LANCZOS)
                    if part.getchannel("A").getextrema()[1] < 8: out8.append(-1); continue
                    out8.append(len(images))
                    images.append(part)
            edge_pieces[rank] = out8
    return edge_pieces[rank]

# what the working buildings of an enemy base do, by their FOE_ number
WORKERS = {"mend-projector": 3, "force-projector": 4, "repair-point": 5, "repair-turret": 6}
NAMES = re.findall(r'"([\w-]+)"', re.search(r"\bNAMES = \[(.*?)\]", (out / "tools/gen_blocks.py").read_text(), re.S).group(1))
UNIT_NAMES = re.findall(r'"([\w-]+)"', re.search(r"UNIT_NAMES = \[(.*?)\]", (out / "tools/gen_blocks.py").read_text(), re.S).group(1))
DIRS = ((1, 0), (0, 1), (-1, 0), (0, -1))             # rotations, y pointing up as in the map

ENEMIES = {2}                                        # the team of the sector being converted: 3 on Erekir

MAKERS = ("-factory", "-fabricator", "-assembler")
RECONSTRUCTORS = ("reconstructor", "refabricator")

def production(w, h, block, teams, raws):
    """The enemy factories: the unit each one is set to make, and the reconstructors its units go through."""
    at = {}                                          # tile -> the building covering it
    for i, b in enumerate(block):
        if teams.get(i) not in ENEMIES or b not in BLOCKS: continue
        size = BLOCKS[b].get("size", 1)
        for dy in range(size):
            for dx in range(size): at[(i % w - (size - 1) // 2 + dx, i // w - (size - 1) // 2 + dy)] = i

    def beyond(i, turn):                             # the tile in front of a building
        reach = BLOCKS[block[i]].get("size", 1) // 2 + 1
        return (i % w + DIRS[turn][0] * reach, i // w + DIRS[turn][1] * reach)

    def follow(i, turn, unit, seen):                 # -> (stages, exit tile)
        here = beyond(i, turn)
        j = at.get(here)
        if j is None or j in seen: return [], here
        b = block[j]
        if b.endswith(RECONSTRUCTORS):
            better = dict(BLOCKS[b]["upgrades"]).get(unit)
            if not better: return [], here
            stages, end = follow(j, raws[j][5] & 3, better, seen | {j})
            return [(j, better, int(BLOCKS[b]["constructTime"]))] + stages, end
        if "payload-conveyor" in b: return follow(j, raws[j][5] & 3, unit, seen | {j})
        if "payload-router" in b:                    # take the way with the most upgrades
            return max((follow(j, t, unit, seen | {j}) for t in range(4)), key=lambda r: len(r[0]))
        return [], here

    makers = []
    for i, b in enumerate(block):
        if teams.get(i) not in ENEMIES or not b.endswith(MAKERS) or b not in BLOCKS or "plans" not in BLOCKS[b]: continue
        plan = int.from_bytes(raws[i][-11:-9], "big", signed=True)
        if b.endswith("assembler"):                  # the bigger unit where a module stands beside it
            size = BLOCKS[b]["size"]
            plan = int(any(o == "basic-assembler-module" and teams.get(j) in ENEMIES
                           and max(abs(j % w - i % w), abs(j // w - i // w)) <= size + 8 for j, o in enumerate(block)))
        elif b.endswith("fabricator") and len(BLOCKS[b]["plans"]) == 1: plan = 0
        if not 0 <= plan < len(BLOCKS[b]["plans"]): continue
        made = BLOCKS[b]["plans"][plan]
        stages, end = follow(i, raws[i][5] & 3, made["unit"], {i})
        makers.append((i, made["unit"], int(made["time"]), stages[:3], end))
    return makers

def convert(number, name):
    teams, raws = {}, {}
    w, h, floor, ore, block = msav.read(msav.map_of(repo, out, name), teams, raws)
    ENEMIES.clear(); ENEMIES.update({2, 3} if name in ("onset", "aegis", "lake", "intersect", "atlas", "basin", "marsh", "peaks", "caldera-erekir", "stronghold", "siege", "crossroads", "ravine", "crevice", "karst", "origin", "split") else {2})
    n = w * h
    makers = production(w, h, block, teams, raws)
    def place(i):                                    # the bottom-left tile of a building, on screen
        size = BLOCKS[block_was[i]].get("size", 1)
        return (i % w - (size - 1) // 2, h - 1 - i // w + (size - 1) // 2)
    block_was = list(block)
    records = []
    for i, unit, ticks, stages, end in makers:
        record = [*place(i), UNIT_NAMES.index(unit), ticks, max(min(end[0], w - 1), 0), max(min(h - 1 - end[1], h - 1), 0), len(stages)]
        for k in range(3):
            j, better, time = stages[k] if k < len(stages) else (None, None, 0)
            record += [*(place(j) if k < len(stages) else (0, 0)), UNIT_NAMES.index(better) if better else 0, time]
        records.append(record)
    with open(out / f"romfs/make{number}.bin", "wb") as f:
        f.write(struct.pack("<H", len(records)))
        for record in records: f.write(struct.pack("<19H", *record))
    # enemy buildings are not part of the ground: they can be destroyed
    foes, fed = [], []
    for i, b in enumerate(block):
        if teams.get(i) not in ENEMIES or b not in BLOCKS: continue
        size = BLOCKS[b].get("size", 1)
        x = i % w - (size - 1) // 2
        y = h - 1 - i // w + (size - 1) // 2                # bottom-left tile on screen
        kind = (2 if b.startswith("core") else 1 if "wall" in b else WORKERS.get(b) or
                (7 if b.endswith(MAKERS) and "plans" in BLOCKS[b] else 8 if b.endswith(RECONSTRUCTORS) else 0))
        if b in TURRETS:                                    # drawn as a base and a head
            kind = 16 + TURRETS.index(b)
            art = pick(f"{b}-preview" if f"{b}-preview" in files else b, 0, 0)
        elif family(b): art = turned(i, block_was, raws, w, h)
        else: art = pick(b, i % w, i // w)
        if art >= 0 or kind == 2:
            foes.append((x, y, size, kind, min(BLOCKS[b]["health"], 65535), max(art, 0)))
            fed.append((b, x, y, size, (4 - (raws[i][5] & 0x7f)) % 4 if i in raws else 0))
        block[i] = "air"
    supply.write(out / f"romfs/supply{number}.bin", fed, BLOCKS)
    foe_cores = [(x + size // 2, y - size // 2) for x, y, size, kind, *_ in foes if kind == 2]
    with open(out / f"romfs/foe{number}.bin", "wb") as f:
        f.write(struct.pack("<H", len(foes)))
        for foe in foes: f.write(struct.pack("<6H", *foe))
    # the base you find already built on Erekir becomes real buildings, placed when the sector is begun
    built = []
    if name in ("onset", "aegis", "lake", "intersect", "atlas", "basin", "marsh", "peaks", "caldera-erekir", "stronghold", "siege", "crossroads", "ravine", "crevice", "karst", "origin", "split"):
        for i, b in enumerate(block):
            if teams.get(i) != 1 or b not in NAMES or b.startswith("core"): continue
            x, y = place(i)
            built.append((NAMES.index(b), x, y, (4 - (raws[i][5] & 0x7f)) % 4 if i in raws else 0))
            block[i] = "air"
    with open(out / f"romfs/pre{number}.bin", "wb") as f:
        f.write(struct.pack("<H", len(built)))
        for one in built: f.write(struct.pack("<4H", *one))
    # layers, row 0 = top of screen (Mindustry's y axis points up)
    layers = [[-1] * n for _ in range(3)]
    ranks = bytearray(n)
    for y in range(h):
        for x in range(w):
            src, dst = (h - 1 - y) * w + x, y * w + x
            vent = floor[src].endswith("-vent")
            ground = floor[src]
            if vent:
                ground = next(g for g in (floor[src][:-5], floor[src][:-5] + "-stone") if variants(g))
            layers[0][dst] = pick(ground, x, y)
            ranks[dst] = floor_rank(ground)
            if ore[src] not in ("air", "spawn"): layers[1][dst] = pick(ore[src], x, y)
            if vent and 0 < x < w - 1 and 0 < y < h - 1 and all(floor[src + dy * w + dx] == floor[src]
                                                              for dy in (-1, 0, 1) for dx in (-1, 0, 1)):
                layers[1][dst] = pick(floor[src], x, y)
            b = block[src]
            if b != "air": layers[2][dst] = turned(src, block_was, raws, w, h) if family(b) else pick(b, x, y)
            if b.endswith("-wall") and layers[2][dst] >= 0 and not BLOCKS.get(b, {}).get("requirements"):
                layers[2][dst] = wall_of(layers[2][dst], layers[1][dst] if ore[src].startswith("ore-wall") or b == "graphitic-wall" else -1)


    # build-mode data: one byte per tile (bit 7 = cannot build, low bits = minable item)
    DROPS = {"sand-floor": "sand", "darksand": "sand"}
    tiles = bytearray(n)
    for y in range(h):
        for x in range(w):
            src, dst = (h - 1 - y) * w + x, y * w + x
            item = ore[src][4:] if ore[src].startswith("ore-") else DROPS.get(floor[src])
            if item and item.startswith("wall-"): item = item[5:]                 # mined from the side
            if block[src] == "graphitic-wall": item = "graphite"
            code = ITEMS.index(item) + 1 if item in ITEMS else 0
            if not code and floor[src].endswith("-vent") and block[src] == "air": code = 31
            b = block[src]
            solid = b != "air" and not ("boulder" in b or "bush" in b)
            # shallow water can be walked and built on; bit 6 lets a pump stand there
            water = "water" in floor[src]
            tar = floor[src] == "tar"
            solid = solid or tar or "slag" in floor[src] or (water and "deep" in floor[src])
            slag = "slag" in floor[src] and b == "air"                    # hovering units cross it
            arky = floor[src] == "arkycite-floor" and b == "air"
            tiles[dst] = code | (0x60 if arky else 0) | (0x40 if water else 0) | (0x60 if tar else 0) | (0x20 if slag else 0) | (0x80 if solid else 0)
    # multiblocks are stored on their centre only: mark the whole core
    for i, b in enumerate(block):
        if b.startswith("core"):
            x, y = i % w, h - 1 - i // w
            size = 4 if b == "core-bastion" else 3           # the map stores the lower left of the middle
            for dy in range(-(size // 2), (size - 1) // 2 + 1):
                for dx in range(-((size - 1) // 2), size // 2 + 1): tiles[(y + dy) * w + x + dx] |= 0x80
    (out / f"romfs/tiles{number}.bin").write_bytes(zlib.compress(bytes(tiles), 9))
    HEAT = {"hotrock": 10, "magmarock": 15}                  # in twentieths, from the game's floors
    heat = bytes(HEAT.get(floor[(h - 1 - y) * w + x], 0) for y in range(h) for x in range(w))
    hot = out / f"romfs/heat{number}.bin"
    if any(heat): hot.write_bytes(zlib.compress(heat, 9))
    else: hot.unlink(missing_ok=True)

    blank = Image.new("RGBA", (TILE, TILE))
    minimap = Image.new("RGB", (w, h))
    colors = [im.resize((1, 1), Image.BOX).getpixel((0, 0)) for im in images]
    for i in range(n):
        for layer in layers:
            s = layer[i]
            if s >= 0 and colors[s][3] > 0:
                minimap.putpixel((i % w, i // w), colors[s][:3])

    for y in range(h):
        for x in range(w):
            low = ranks[y * w + x]
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    if 0 <= x + dx < w and 0 <= y + dy < h and ranks[(y + dy) * w + x + dx] > low: pieces(ranks[(y + dy) * w + x + dx])
    # mapN.bin: width, height, core x, core y, spawn count, spawns, then 3 layers of int16 sprite ids
    # and one byte per tile, the rank of its floor among those that blend
    cores = [(i % w, h - 1 - i // w) for i, b in enumerate(block) if b.startswith("core") and teams.get(i) == 1]
    core = cores[len(cores) // 2] if cores else (w // 2, h // 2)     # the port plays with one core
    spawns = [(i % w, h - 1 - i // w) for i, o in enumerate(ore) if o == "spawn"][:32]
    spawns = spawns or foe_cores[:32]                 # attack waves come out of the enemy cores
    header = struct.pack("<5H", w, h, *core, len(spawns))
    header += b"".join(struct.pack("<2H", sx, sy) for sx, sy in spawns + [(0, 0)] * (32 - len(spawns)))
    body = b"".join(struct.pack(f"<{n}h", *layer) for layer in layers) + bytes(ranks)
    (out / f"romfs/map{number}.bin").write_bytes(header + zlib.compress(body, 9))
    if max(w, h) > 512:                                # a texture past 512 takes four times the memory
        minimap = minimap.resize((w // 2, h // 2), Image.BOX)
    minimap.save(gfx / f"minimap{number}.png")
    (gfx / f"minimap{number}.t3s").write_text(f"-f rgb565 -z auto\nminimap{number}.png\n")
    print(f"{name}: {w}x{h}, core {core}, spawns {spawns}")

for number, name in enumerate(names): convert(number, name)
# edges.bin: for each floor rank from 1, the eight border sprites (-1: none)
top = max(edge_pieces) if edge_pieces else 0
(out / "romfs/edges.bin").write_bytes(struct.pack("<H", top)
    + b"".join(struct.pack("<8h", *edge_pieces.get(rank, [-1] * 8)) for rank in range(1, top + 1)))

split, area = len(images), 0          # one texture holds 1024x1024, the rest goes in a second
for k, im in enumerate(images):
    area += (im.width + 2) * (im.height + 2)
    if area > 850_000:
        split = k
        break
(out / "source/sprites.h").write_text(f"// generated by tools/convert.py\n#define ATLAS_SPLIT {split}\n" + "".join(
    f"static const int {k}[{len(v)}] = {{{', '.join(map(str, v))}}};\n" for k, v in ids.items()))
for k, im in enumerate(images):
    im.save(gfx / f"s{k:03d}.png")
for sheet, first, last in (("atlas", 0, split), ("atlas2", split, len(images))):
    lines = ["--atlas -f rgba8888 -z auto", ""] + [f"s{k:03d}.png" for k in range(first, last)]
    (gfx / f"{sheet}.t3s").write_text("\n".join(lines) + "\n")
print(f"{len(images)} sprites, missing {sorted(missing)}")

# The little pictures the logic display's draw image paints: items, fluids, units and blocks, 16 pixels of
# RGBA4 each, after a count of each kind.
import struct
def art_of(name):
    for key in (name, f"item-{name}", f"liquid-{name}", f"{name}-preview", f"{name}-bottom", f"{name}-0-0", f"{name}1", f"{name}-top-0"):
        if key in files:
            im = Image.open(files[key]).convert("RGBA")
            im.thumbnail((16, 16), Image.BOX)
            out16 = Image.new("RGBA", (16, 16))
            out16.paste(im, ((16 - im.width) // 2, (16 - im.height) // 2))
            return b"".join(struct.pack("<H", (r >> 4) << 12 | (g >> 4) << 8 | (b >> 4) << 4 | a >> 4) for r, g, b, a in out16.getdata())
    return bytes(512)
blocks_h = (out / "source/blocks_gen.h").read_text()
item_names = re.findall(r'"([\w-]+)"', re.search(r"LOGIC_ITEM_NAMES\[ITEM_COUNT\] = \{(.*?)\};", blocks_h).group(1))
unit_names = re.findall(r'"([\w-]+)"', re.search(r"LOGIC_UNIT_NAMES\[UNIT_TYPES\] = \{(.*?)\};", blocks_h).group(1))
block_names = re.findall(r'^    \{"([\w-]+)"', re.search(r"BLOCKS\[\d+\] = \{(.*?)\n\};", blocks_h, re.S).group(1), re.M)
fluid_names = ["water", "oil", "slag", "cryofluid", "hydrogen", "ozone", "cyanogen", "nitrogen", "arkycite"]
groups = [item_names, fluid_names, unit_names, block_names]
(out / "romfs/logic_icons.bin").write_bytes(struct.pack("<4H", *map(len, groups)) + b"".join(art_of(n) for g in groups for n in g))
