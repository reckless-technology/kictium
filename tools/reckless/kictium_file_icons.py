#!/usr/bin/env python3
#
# This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
# Copyright Reckless Technology.
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-only
#
"""Draw the Kictium file-type icons: a white document page with a folded corner, carrying the element hexagon badge of
the program that opens the file, so a file matches its program.

The artwork is original. The hexagons are the program icons' own art, read from resources/kictium/ (the master and
small form for the project manager, variants/ for the editors; made by tools/reckless/kictium_icons.py). Types that share a program's mark also carry a small drawing of
their contents on the page, so they still differ; the owner is colorblind, so nothing relies on hue.

The committed output means a build never needs Inkscape; run this script only when the artwork or the list of types
changes. Needs Inkscape 1.x and Pillow. Run from anywhere:

    python3 tools/reckless/kictium_file_icons.py                      # SVG sources and PNGs into resources/kictium/files/
    python3 tools/reckless/kictium_file_icons.py --contact-sheet FILE # also the labeled contact sheet, written to FILE

Output, under resources/kictium/files/:
    svg/kictium-file-<id>.svg         the icon, for 32 px and above
    svg/kictium-file-<id>-small.svg   the simplified form for 24 px: wider page, the program's small hexagon
    svg/kictium-file-<id>-16.svg      the 16 px form: the program's small hexagon alone, no page (owner, 2026-11-29)
    png/kictium-file-<id>-<size>.png  16, 32, 48 and 128 px
    windows/kictium-file-<id>.ico     16, 24, 32, 48, 64 and 256 px, for the resource files and file associations
    macos/kictium-file-<id>.icns      16 to 1024 px, for CFBundleDocumentTypes
"""

import argparse
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUTPUT = REPO / "resources" / "kictium" / "files"
SIZES = [16, 32, 48, 128]
SMALL_BELOW = 32
ICO_SIZES = [16, 24, 32, 48, 64, 256]
ICNS_ENTRIES = [("icp4", 16), ("icp5", 32), ("icp6", 64), ("ic07", 128), ("ic08", 256), ("ic09", 512), ("ic10", 1024)]

# Palette shared with the program icons.
GOLD_LIGHT, GOLD_DARK = "#F3D27A", "#B8892B"
BLUE_LIGHT, BLUE_DARK = "#3556D6", "#1C2F8F"
INK = "#182766"
ORANGE = "#FF8A1F"
PAGE_LIGHT, PAGE_DARK = "#FFFFFF", "#E4E8F5"

# id, program mark (the sources' file stem), description, extensions, whether a contents drawing is carried.
FILE_TYPES = [
    ("project", "kt", "Project", ".kicad_pro, .pro", True),
    ("schematic", "sc", "Schematic", ".kicad_sch, .sch", False),
    ("pcb", "pc", "Printed circuit board", ".kicad_pcb", True),
    ("symbol", "sy", "Symbol library", ".kicad_sym", False),
    ("footprint", "fp", "Footprint", ".kicad_mod", False),
    ("drawing-sheet", "ds", "Drawing sheet", ".kicad_wks", False),
    ("design-rules", "pc", "Custom design rules (PCB editor's mark)", ".kicad_dru", True),
    ("project-settings", "kt", "Project local settings (project manager's mark)", ".kicad_prl", True),
    ("gerber", "gb", "Gerber", ".gbr and the .g* layer files", True),
    ("gerber-job", "gb", "Gerber job", ".gbrjob", True),
    ("drill", "gb", "Excellon drill", ".drl", True),
]
MARK_NAMES = {"kt": "Kt", "sc": "Sc", "pc": "Pc", "sy": "Sy", "fp": "Fp", "ds": "Ds", "gb": "Gb"}
KICTIUM = REPO / "resources" / "kictium"
# The program mark -> its full and its small art, in resources/kictium/.
SOURCES = {
    "kt": (KICTIUM / "kictium-svg11.svg", KICTIUM / "kictium-small.svg"),
    "sc": (KICTIUM / "variants" / "kictium-sch.svg", KICTIUM / "variants" / "kictium-sch-small.svg"),
    "sy": (KICTIUM / "variants" / "kictium-libedit.svg", KICTIUM / "variants" / "kictium-libedit-small.svg"),
    "pc": (KICTIUM / "variants" / "kictium-pcb.svg", KICTIUM / "variants" / "kictium-pcb-small.svg"),
    "fp": (KICTIUM / "variants" / "kictium-modedit.svg", KICTIUM / "variants" / "kictium-modedit-small.svg"),
    "ds": (KICTIUM / "variants" / "kictium-dws.svg",
           KICTIUM / "variants" / "kictium-dws-small.svg"),
    "gb": (KICTIUM / "variants" / "kictium-gbr.svg", KICTIUM / "variants" / "kictium-gbr-small.svg"),
}

# Drawings, in a 64 x 44 box centered on (64, 46) of the 128 x 128 canvas. All ink, all the same weight.
STROKE = f'fill="none" stroke="{INK}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"'
SOLID = f'fill="{INK}"'
DRAWINGS = {
    # a root node with two children below it, joined by lines: a project tree
    "project": f'<rect x="52" y="24" width="24" height="12" rx="2" {SOLID}/>'
    f'<path d="M64 36 V48 M40 48 H88 M40 48 V56 M88 48 V56" {STROKE}/>'
    f'<rect x="28" y="54" width="24" height="12" rx="2" {SOLID}/><rect x="76" y="54" width="24" height="12" rx="2" {SOLID}/>',
    # a resistor between two wires
    "schematic": f'<path d="M30 46 H48 L52 34 L60 58 L68 34 L76 58 L80 46 H98" {STROKE}/>'
    f'<circle cx="30" cy="46" r="4" {SOLID}/><circle cx="98" cy="46" r="4" {SOLID}/>',
    # a board outline with a trace and two vias
    "pcb": f'<rect x="32" y="26" width="64" height="40" rx="4" {STROKE}/>'
    f'<path d="M44 56 H62 L72 36 H84" {STROKE}/><circle cx="44" cy="56" r="5" {SOLID}/><circle cx="84" cy="36" r="5" {SOLID}/>',
    # a chip body with pins either side
    "symbol": f'<rect x="46" y="26" width="36" height="40" {STROKE}/>'
    f'<path d="M30 36 H46 M30 56 H46 M82 36 H98 M82 56 H98" {STROKE}/>',
    # two solid pads inside a dashed courtyard
    "footprint": f'<rect x="32" y="30" width="64" height="32" fill="none" stroke="{INK}" stroke-width="3" stroke-dasharray="7 5"/>'
    f'<rect x="40" y="38" width="16" height="16" {SOLID}/><rect x="72" y="38" width="16" height="16" {SOLID}/>',
    # a frame with a title block in its corner
    "drawing-sheet": f'<rect x="30" y="24" width="68" height="44" {STROKE}/>'
    f'<rect x="68" y="50" width="30" height="18" {SOLID}/>',
    # a dimension line with arrow heads, between two edges
    "design-rules": f'<path d="M32 30 V62 M96 30 V62 M32 46 H96" {STROKE}/>'
    f'<path d="M44 38 L32 46 L44 54 M84 38 L96 46 L84 54" {STROKE}/>',
    # two slider tracks with knobs
    "project-settings": f'<path d="M30 34 H98 M30 58 H98" {STROKE}/>'
    f'<circle cx="52" cy="34" r="8" {SOLID}/><circle cx="78" cy="58" r="8" {SOLID}/>',
    # a round flash with a track leaving it: Gerber apertures
    "gerber": f'<circle cx="46" cy="46" r="14" {SOLID}/><path d="M46 46 H96" fill="none" stroke="{INK}" stroke-width="9" stroke-linecap="round"/>',
    # three stacked layer bars: the job's list of layers
    "gerber-job": f'<rect x="32" y="26" width="64" height="9" rx="2" {SOLID}/><rect x="32" y="41" width="64" height="9" rx="2" {SOLID}/>'
    f'<rect x="32" y="56" width="64" height="9" rx="2" {SOLID}/>',
    # drilled holes: rings with a cross-hair
    "drill": f'<circle cx="42" cy="38" r="9" {STROKE}/><circle cx="82" cy="38" r="9" {STROKE}/><circle cx="62" cy="58" r="9" {STROKE}/>'
    f'<path d="M42 33 V43 M37 38 H47 M82 33 V43 M77 38 H87 M62 53 V63 M57 58 H67" {STROKE}/>',
}

def hexagon(mark, is_small, x, y, height):
    """The program's hexagon as a nested <svg> whose box is x, y, height tall (the art is 824 x 944)."""
    text = SOURCES[mark][1 if is_small else 0].read_text()
    inner = text[text.index(">", text.index("<svg")) + 1 : text.rindex("</svg>")]
    width = height * 824 / 944
    return f'<svg x="{x}" y="{y}" width="{width:.2f}" height="{height}" viewBox="100 40 824 944">{inner}</svg>'


def full_svg(identifier, mark, description, has_drawing):
    drawing = ""
    if has_drawing:
        drawing = f'<g transform="translate(10 12) scale(0.6)">{DRAWINGS[identifier]}</g>'
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128" role="img">
  <title>Kictium file icon: {description}</title>
  <defs><linearGradient id="fold" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{GOLD_LIGHT}"/><stop offset="1" stop-color="{GOLD_DARK}"/></linearGradient></defs>
  <path d="M20 6 H80 L108 34 V122 H20 Z" fill="#FFFFFF" stroke="{BLUE_DARK}" stroke-width="4" stroke-linejoin="round"/>
  <path d="M80 6 V34 H108 Z" fill="url(#fold)" stroke="{BLUE_DARK}" stroke-width="4" stroke-linejoin="round"/>
  {drawing}
  {hexagon(mark, False, 46, 50, 72)}
</svg>
"""


def small_svg(identifier, mark, description, has_drawing):
    # A wider page with a thick outline; the drawing is bolder and the hexagon is the program's small form.
    drawing = ""
    if has_drawing:
        bold = DRAWINGS[identifier].replace('stroke-width="4"', 'stroke-width="9"').replace('stroke-width="3"', 'stroke-width="8"')
        drawing = f'<g transform="translate(-2 10) scale(0.55)">{bold}</g>'
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128" role="img">
  <title>Kictium file icon, small sizes: {description}</title>
  <path d="M8 4 H82 L120 42 V124 H8 Z" fill="#FFFFFF" stroke="{BLUE_DARK}" stroke-width="8" stroke-linejoin="round"/>
  <path d="M82 4 V42 H120 Z" fill="{GOLD_LIGHT}" stroke="{BLUE_DARK}" stroke-width="8" stroke-linejoin="round"/>
  {drawing}
  {hexagon(mark, True, 42, 32, 92)}
</svg>
"""


def hexagon_only_svg(mark, description):
    # 16 px: no page, only the program's small hexagon, filling the canvas.
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128" role="img">
  <title>Kictium file icon, 16 px: {description}</title>
  {hexagon(mark, True, 8.5, 0, 128)}
</svg>
"""


def run_inkscape(arguments):
    environment = {"PATH": "/usr/bin:/bin:/usr/local/bin", "HOME": tempfile.gettempdir(), "DBUS_SESSION_BUS_ADDRESS": ""}
    subprocess.run(["inkscape", *arguments], check=True, capture_output=True, env=environment)


def outline_text(svg_text, destination):
    """Write the SVG with its <text> converted to paths, so rendering needs no font."""
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "source.svg"
        source.write_text(svg_text)
        run_inkscape(["--export-text-to-path", "--export-plain-svg", "-o", str(destination), str(source)])
    text = destination.read_text()
    # Inkscape adds editor metadata; keep the committed file small and stable.
    text = re.sub(r"<metadata.*?</metadata>", "", text, flags=re.S)
    text = re.sub(r'\s(inkscape|sodipodi):[a-z\-]+="[^"]*"', "", text)
    destination.write_text(text)


def render_png(svg_path, size, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    run_inkscape(["--export-type=png", "-w", str(size), "-h", str(size), "-o", str(destination), str(svg_path)])


def write_ico(output, pngs_by_size):
    """A Windows .ico made of PNG-encoded images."""
    output.parent.mkdir(parents=True, exist_ok=True)
    sizes = sorted(pngs_by_size)
    directory, body = b"", b""
    offset = 6 + 16 * len(sizes)
    for size in sizes:
        data = pngs_by_size[size]
        directory += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset + len(body))
        body += data
    output.write_bytes(struct.pack("<HHH", 0, 1, len(sizes)) + directory + body)


def write_icns(output, pngs_by_type):
    """A macOS .icns made of PNG-encoded entries."""
    output.parent.mkdir(parents=True, exist_ok=True)
    body = b"".join(code.encode() + struct.pack(">I", 8 + len(data)) + data for code, data in pngs_by_type)
    output.write_bytes(b"icns" + struct.pack(">I", 8 + len(body)) + body)


def source_for_size(identifier, size):
    """The form drawn for a size: the program's hexagon alone below 24, the small form below 32, else the full form."""
    prefix = OUTPUT / "svg" / f"kictium-file-{identifier}"
    return Path(f"{prefix}-16.svg" if size < 24 else f"{prefix}-small.svg" if size < SMALL_BELOW else f"{prefix}.svg")


def write_platform_icons(identifier):
    """The .ico and .icns for a file type, from renders made in a scratch folder (only 16 to 128 px are committed)."""
    with tempfile.TemporaryDirectory() as folder:
        renders = {}
        for size in sorted(set(ICO_SIZES) | {size for _, size in ICNS_ENTRIES}):
            path = Path(folder) / f"{size}.png"
            render_png(source_for_size(identifier, size), size, path)
            renders[size] = path.read_bytes()
        write_ico(OUTPUT / "windows" / f"kictium-file-{identifier}.ico", {size: renders[size] for size in ICO_SIZES})
        write_icns(OUTPUT / "macos" / f"kictium-file-{identifier}.icns", [(code, renders[size]) for code, size in ICNS_ENTRIES])


def contact_sheet(destination):
    from PIL import Image, ImageDraw, ImageFont

    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 14)
    bold = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 14)
    label_width, gap, row_height = 270, 24, 152
    column = [size + gap for size in SIZES]
    panel_width = sum(column) + gap
    width = label_width + panel_width * 2 + 20
    height = 56 + row_height * len(FILE_TYPES) + 130
    sheet = Image.new("RGB", (width, height), (255, 255, 255))
    draw = ImageDraw.Draw(sheet)
    dark_left = label_width + panel_width
    draw.rectangle((dark_left, 0, width, height), fill=(32, 34, 40))
    draw.text((10, 8), "Kictium file-type icons: draft for approval (#204)", font=bold, fill=(0, 0, 0))
    for origin, name, color in ((label_width, "on light", (0, 0, 0)), (dark_left, "on dark", (235, 235, 235))):
        x = origin + gap // 2
        draw.text((x, 30), name, font=bold, fill=color)
        for size in SIZES:
            x += size + gap
    y = 56
    for identifier, mark, description, extensions, _ in FILE_TYPES:
        draw.text((10, y + 40), f"{MARK_NAMES[mark]}  {description.split(" (")[0]}", font=bold, fill=(0, 0, 0))
        draw.text((10, y + 62), extensions, font=font, fill=(70, 70, 70))
        for origin, text_color in ((label_width, (90, 90, 90)), (dark_left, (170, 170, 170))):
            x = origin + gap // 2
            for size in SIZES:
                icon = Image.open(OUTPUT / "png" / f"kictium-file-{identifier}-{size}.png").convert("RGBA")
                sheet.paste(icon, (x, y + (128 - size) // 2 + 6), icon)
                draw.text((x, y + 138), f"{size}", font=font, fill=text_color)
                x += size + gap
        y += row_height
    # A magnified copy of the 16 px forms, to judge legibility; nearest-neighbor so the pixels stay visible.
    draw.text((10, y + 4), "16 px forms, magnified 4x", font=bold, fill=(0, 0, 0))
    x = 10
    for identifier, *_ in FILE_TYPES:
        icon = Image.open(OUTPUT / "png" / f"kictium-file-{identifier}-16.png").convert("RGBA")
        big = icon.resize((64, 64), Image.NEAREST)
        sheet.paste(big, (x, y + 24), big)
        x += 72
    sheet.save(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--contact-sheet", type=Path, help="also write the labeled contact sheet to this PNG file")
    arguments = parser.parse_args()
    (OUTPUT / "svg").mkdir(parents=True, exist_ok=True)
    for identifier, mark, description, _, has_drawing in FILE_TYPES:
        full_path = OUTPUT / "svg" / f"kictium-file-{identifier}.svg"
        small_path = OUTPUT / "svg" / f"kictium-file-{identifier}-small.svg"
        outline_text(full_svg(identifier, mark, description, has_drawing), full_path)
        outline_text(small_svg(identifier, mark, description, has_drawing), small_path)
        hexagon_only_path = OUTPUT / "svg" / f"kictium-file-{identifier}-16.svg"
        outline_text(hexagon_only_svg(mark, description), hexagon_only_path)
        for size in SIZES:
            render_png(source_for_size(identifier, size), size, OUTPUT / "png" / f"kictium-file-{identifier}-{size}.png")
        write_platform_icons(identifier)
    if arguments.contact_sheet:
        arguments.contact_sheet.parent.mkdir(parents=True, exist_ok=True)
        contact_sheet(arguments.contact_sheet)
    return 0


if __name__ == "__main__":
    sys.exit(main())
