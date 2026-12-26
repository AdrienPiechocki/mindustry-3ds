#!/usr/bin/env python3
"""The bitmap letters of the logic display: PIL's built-in font, as bit rows."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

font = ImageFont.load_default_imagefont()
rows = []
for code in range(32, 127):
    im = Image.new("1", (6, 11))
    ImageDraw.Draw(im).text((0, 0), chr(code), font=font, fill=1)
    rows.append([sum(1 << x for x in range(6) if im.getpixel((x, y))) for y in range(11)])
out = ["// Made by tools/gen_font.py.", "#define FONT_WIDTH 6", "#define FONT_HEIGHT 11", "#define FONT_ADVANCE 7",
       "#define FONT_LINE 13", "static const unsigned char FONT[95][11] = {"]
out += ["    {" + ", ".join(map(str, r)) + "}," for r in rows]
out.append("};")
(Path(__file__).resolve().parents[1] / "source/logic_font.h").write_text("\n".join(out) + "\n")
