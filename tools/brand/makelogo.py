"""Builds the YoVox logo SVGs (text as outlines) from DejaVu Sans Bold.

Usage: python3 makelogo.py <font.ttf> <outdir>  (see assets/brand/README.md)
Writes yovox-logo.svg, yovox-logo-light.svg, yovox-icon.svg (the PNGs are
rendered from these afterwards).
"""
import sys
import uharfbuzz as hb
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.boundsPen import BoundsPen

fontPath, outDir = sys.argv[1], sys.argv[2]
tt = TTFont(fontPath)
glyphSet = tt.getGlyphSet()
upem = tt["head"].unitsPerEm
hbFont = hb.Font(hb.Face(hb.Blob.from_file_path(fontPath)))


def shape(text):
    buf = hb.Buffer()
    buf.add_str(text)
    buf.guess_segment_properties()
    hb.shape(hbFont, buf, {"kern": True, "liga": False})
    names = [hbFont.glyph_to_string(i.codepoint) for i in buf.glyph_infos]
    return names, [(p.x_advance, p.x_offset, p.y_offset) for p in buf.glyph_positions]


def layout(text, size, x, baseline, tracking=0.0):
    """Returns [(pathData, inkBounds)] per glyph, in px, y down."""
    s = size / upem
    names, positions = shape(text)
    out, penX = [], x
    for name, (adv, xo, yo) in zip(names, positions):
        t = (s, 0, 0, -s, penX + xo * s, baseline - yo * s)
        svg = SVGPathPen(glyphSet, ntos=lambda v: ("%.2f" % v).rstrip("0").rstrip("."))
        glyphSet[name].draw(TransformPen(svg, t))
        bp = BoundsPen(glyphSet)
        glyphSet[name].draw(TransformPen(bp, t))
        out.append((svg.getCommands(), bp.bounds))
        penX += adv * s + tracking
    return out


def inkBox(glyphs):
    boxes = [b for _, b in glyphs if b is not None]
    # BoundsPen works in the transformed space; y is flipped, so take min/max.
    return (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))


# --- Wordmark -----------------------------------------------------------
S = 200.0                      # "YoVox" size
SUB = S * 10.0 / 32.0          # "VOCAL SUITE": the plugin's 10 px under 32 px
word = layout("YoVox", S, 0.0, 0.0)
wx0, wy0, wx1, wy1 = inkBox(word)
word = layout("YoVox", S, -wx0, 0.0)          # ink starts at x = 0
wordWidth = wx1 - wx0

# Spread "VOCAL SUITE" so its ink spans exactly the width of "YoVox".
natural = layout("VOCAL SUITE", SUB, 0.0, 0.0)
nx0, ny0, nx1, ny1 = inkBox(natural)
gaps = len("VOCAL SUITE") - 1
tracking = (wordWidth - (nx1 - nx0)) / gaps
capHeight = ny1 - ny0                          # flipped: this is the cap height
gap = 0.2 * S
subBaseline = gap + capHeight
sub = layout("VOCAL SUITE", SUB, -nx0, subBaseline, tracking)
print("tracking %.1f px = %.2f em (the plugin uses 0.20 em)" % (tracking, tracking / SUB))

pad = 0.14 * S
top = wy0 - pad                                # wy0 is the top of the tallest letter (negative)
bottom = subBaseline + pad
left, right = -pad, wordWidth + pad
vb = (left, top, right - left, bottom - top)


def wordmarkSvg(yo, vox, subColour, subOpacity, title):
    paths = lambda gl: "".join('<path d="%s"/>' % d for d, _ in gl)
    op = "" if subOpacity >= 1.0 else ' fill-opacity="%.2f"' % subOpacity
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="%.2f %.2f %.2f %.2f" width="%d" height="%d">\n'
        '  <title>%s</title>\n'
        '  <g id="yo" fill="%s">%s</g>\n'
        '  <g id="vox" fill="%s">%s</g>\n'
        '  <g id="vocal-suite" fill="%s"%s>%s</g>\n'
        '</svg>\n'
        % (vb + (round(vb[2]), round(vb[3]), title, yo, paths(word[:2]), vox, paths(word[2:]), subColour, op, paths(sub)))
    )


# For light backgrounds: the plugin's Silver look.
open(outDir + "/yovox-logo.svg", "w").write(
    wordmarkSvg("#1c1f24", "#8a5a14", "#6f747c", 1.0, "YoVox vocal suite"))
# For dark backgrounds: the plugin's Black look.
open(outDir + "/yovox-logo-light.svg", "w").write(
    wordmarkSvg("#eeeeee", "#d4a85a", "#ffffff", 0.45, "YoVox vocal suite (for dark backgrounds)"))

# --- Icon: a gold voice waveform on the plugin's black panel -------------
heights = [0.18, 0.40, 0.70, 0.95, 0.60, 1.0, 0.75, 0.42, 0.20]
barW, barGap, maxH = 52.0, 30.0, 600.0
x = (1024.0 - (len(heights) * barW + (len(heights) - 1) * barGap)) / 2.0
bars = []
for h in heights:
    hh = max(barW, h * maxH)
    bars.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" rx="%.1f"/>' % (x, 512.0 - hh / 2.0, barW, hh, barW / 2.0))
    x += barW + barGap
icon = (
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">\n'
    '  <title>YoVox icon</title>\n'
    '  <defs>\n'
    '    <linearGradient id="panel" x1="0" y1="0" x2="0" y2="1">'
    '<stop offset="0" stop-color="#2a2d33"/><stop offset="1" stop-color="#111215"/></linearGradient>\n'
    '    <linearGradient id="gold" gradientUnits="userSpaceOnUse" x1="0" y1="212" x2="0" y2="812">'
    '<stop offset="0" stop-color="#efd595"/><stop offset="0.5" stop-color="#d4a85a"/><stop offset="1" stop-color="#a8772a"/></linearGradient>\n'
    '  </defs>\n'
    '  <rect width="1024" height="1024" rx="228" fill="url(#panel)"/>\n'
    '  <rect x="6" y="6" width="1012" height="1012" rx="222" fill="none" stroke="#ffffff" stroke-opacity="0.08" stroke-width="4"/>\n'
    '  <g id="waveform" fill="url(#gold)">%s</g>\n'
    '</svg>\n' % "".join(bars)
)
open(outDir + "/yovox-icon.svg", "w").write(icon)
print("viewBox", ["%.1f" % v for v in vb])
