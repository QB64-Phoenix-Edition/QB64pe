#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.10"
# dependencies = ["fonttools==4.60.1", "pillow==11.3.0"]
# ///
"""Creates the tiny color fonts that are used by the tests.

    uv run tests/fonts/make_color_fonts.py

All fonts have 1000 units per em, an ascent of 1000 and no descent, so at a size of 32 pixels a glyph is exactly 32 pixels
high. Glyphs are 1000 units wide:

    A   The left half is red (#FF0000), the right half is green (#00FF00)
    B   The left half is blue (#0000FF), the right half uses the text color (only in the COLR fonts, white otherwise)
    C   No color, a full square
    D   A gradient from red on the left to blue on the right (only in the COLRv1 font, otherwise the same as A)
    AC  "AC" is a ligature: a full yellow (#FFFF00) square

color-tall.ttf only has A in color, and an ascent of 500 in one of its tables.
"""

import io
from pathlib import Path

from fontTools.colorLib.builder import buildCOLR, buildCPAL
from fontTools.feaLib.builder import addOpenTypeFeaturesFromString
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import newTable
from fontTools.ttLib.tables import ttProgram  # noqa: F401 (needed by the glyf table)
from fontTools.ttLib.tables.BitmapGlyphMetrics import BigGlyphMetrics, SmallGlyphMetrics
from fontTools.ttLib.tables.C_B_D_T_ import cbdt_bitmap_format_17
from fontTools.ttLib.tables.E_B_L_C_ import Strike as LocStrike, eblc_index_sub_table_1, BitmapSizeTable, SbitLineMetrics
from fontTools.ttLib.tables.sbixGlyph import Glyph as SbixGlyph
from fontTools.ttLib.tables.sbixStrike import Strike as SbixStrike
from PIL import Image

OUTPUT = Path(__file__).parent
SIZE = 64  # of the bitmaps
RED, GREEN, BLUE, YELLOW, WHITE = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0), (255, 255, 255)
ORDER = [".notdef", "A", "B", "C", "D", "A_C", "left", "right", "full"]
FOREGROUND = 0xFFFF


def box(x0, x1):
    pen = TTGlyphPen(None)
    pen.moveTo((x0, 0))
    pen.lineTo((x0, 1000))
    pen.lineTo((x1, 1000))
    pen.lineTo((x1, 0))
    pen.closePath()
    return pen.glyph()


def new_font(name):
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(ORDER)
    fb.setupCharacterMap({ord(c): c for c in "ABCD"})
    glyphs = {name: box(0, 1000) for name in ORDER}
    glyphs["left"], glyphs["right"] = box(0, 500), box(500, 1000)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({name: (1000, 500 if name == "right" else 0) for name in ORDER})
    fb.setupHorizontalHeader(ascent=1000, descent=0)
    fb.setupNameTable({"familyName": name, "styleName": "Regular"})
    fb.setupOS2(sTypoAscender=1000, sTypoDescender=0, usWinAscent=1000, usWinDescent=0)
    fb.setupPost()
    fb.font["head"].created = fb.font["head"].modified = 3786912000
    fb.font.recalcTimestamp = False
    addOpenTypeFeaturesFromString(fb.font, "feature ccmp { sub A C by A_C; } ccmp;")
    return fb.font


def palette():
    return buildCPAL([[tuple(v / 255 for v in color) + (1.0,) for color in (RED, GREEN, BLUE, YELLOW)]])


def save(font, name):
    font.save(OUTPUT / name)
    print(name, (OUTPUT / name).stat().st_size)


def solid(glyph, index):
    return {"Format": 10, "Glyph": glyph, "Paint": {"Format": 2, "PaletteIndex": index, "Alpha": 1.0}}


def layers(*paints):
    return {"Format": 1, "Layers": list(paints)}


def png(left, right):
    image = Image.new("RGBA", (SIZE, SIZE), left + (255,))
    image.paste(right + (255,), (SIZE // 2, 0, SIZE, SIZE))
    data = io.BytesIO()
    image.save(data, "PNG")
    return data.getvalue()


BITMAPS = {"A": png(RED, GREEN), "B": png(BLUE, WHITE), "D": png(RED, GREEN), "A_C": png(YELLOW, YELLOW)}


def make_colr0():
    font = new_font("QB64PE Test COLRv0")
    font["CPAL"] = palette()
    font["COLR"] = buildCOLR({
        "A": [("left", 0), ("right", 1)],
        "B": [("left", 2), ("right", FOREGROUND)],
        "D": [("left", 0), ("right", 1)],
        "A_C": [("full", 3)],
    }, version=0)
    save(font, "color-colr0.ttf")


def make_tall():
    """Like Segoe UI Emoji: the glyphs are higher than what hhea says, only OS/2 has the real height"""
    font = new_font("QB64PE Test Tall")
    font["CPAL"] = palette()
    font["COLR"] = buildCOLR({"A": [("left", 0), ("right", 1)]}, version=0)
    font["hhea"].ascent = font["OS/2"].sTypoAscender = 500
    save(font, "color-tall.ttf")


def make_colr1():
    font = new_font("QB64PE Test COLRv1")
    font["CPAL"] = palette()
    line = {"Extend": "pad", "ColorStop": [{"StopOffset": 0.0, "PaletteIndex": 0, "Alpha": 1.0}, {"StopOffset": 1.0, "PaletteIndex": 2, "Alpha": 1.0}]}
    font["COLR"] = buildCOLR({
        "A": layers(solid("left", 0), {"Format": 14, "Paint": solid("left", 1), "dx": 500, "dy": 0}),  # moves the left half to the right
        "B": layers(solid("left", 2), solid("right", FOREGROUND)),
        "D": {"Format": 10, "Glyph": "full", "Paint": {"Format": 4, "ColorLine": line, "x0": 0, "y0": 0, "x1": 1000, "y1": 0, "x2": 0, "y2": 1000}},
        "A_C": solid("full", 3),
    }, version=1)
    save(font, "color-colr1.ttf")


def make_sbix():
    font = new_font("QB64PE Test sbix")
    table = font["sbix"] = newTable("sbix")
    table.version, table.flags = 1, 1
    strike = SbixStrike(ppem=SIZE, resolution=72)
    for name in ORDER:
        if name in BITMAPS:
            strike.glyphs[name] = SbixGlyph(glyphName=name, graphicType="png ", originOffsetX=0, originOffsetY=0, imageData=BITMAPS[name])
        else:
            strike.glyphs[name] = SbixGlyph(glyphName=name)
    table.strikes = {SIZE: strike}
    save(font, "color-sbix.ttf")


def make_cbdt():
    font = new_font("QB64PE Test CBDT")
    data, location = newTable("CBDT"), newTable("CBLC")
    data.version = location.version = 3.0
    names = [name for name in ORDER if name in BITMAPS]

    glyphs = {}
    for name in names:
        glyph = cbdt_bitmap_format_17(b"", font)
        glyph.metrics = SmallGlyphMetrics()
        glyph.metrics.height = glyph.metrics.width = glyph.metrics.BearingY = glyph.metrics.Advance = SIZE
        glyph.metrics.BearingX = 0
        glyph.imageData = BITMAPS[name]
        glyphs[name] = glyph
    data.strikeData = [glyphs]

    strike = LocStrike()
    size = strike.bitmapSizeTable = BitmapSizeTable()
    size.colorRef, size.ppemX, size.ppemY, size.bitDepth, size.flags = 0, SIZE, SIZE, 32, 1
    for direction in ("hori", "vert"):
        line = SbitLineMetrics()
        for field in ("caretSlopeNumerator", "caretSlopeDenominator", "caretOffset", "minOriginSB", "minAdvanceSB", "maxBeforeBL", "minAfterBL", "pad1", "pad2"):
            setattr(line, field, 0)
        line.ascender, line.descender, line.widthMax = SIZE, 0, SIZE
        setattr(size, direction, line)
    for group in (names[:-1], names[-1:]):  # glyph indexes must be consecutive in a sub table
        for run in ([g for g in group if g in "AB"], [g for g in group if g not in "AB"]):
            if run:
                sub = eblc_index_sub_table_1(b"", font)
                sub.indexFormat, sub.imageFormat, sub.names = 1, 17, run
                strike.indexSubTables.append(sub)
    location.strikes = [strike]
    font["CBDT"], font["CBLC"] = data, location
    save(font, "color-cbdt.ttf")


make_colr0()
make_tall()
make_colr1()
make_sbix()
make_cbdt()
