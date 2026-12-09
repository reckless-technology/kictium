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
"""Render the Kictium icons from resources/kictium/kictium-svg11.svg.

The committed output means a build never needs Inkscape; run this script only when the artwork or the list of programs
changes. Needs Inkscape 1.x and Pillow. Run from anywhere:

    python3 tools/reckless/kictium_icons.py                 # the project manager's icons
    python3 tools/reckless/kictium_icons.py --editors       # also every editor's variant
    python3 tools/reckless/kictium_icons.py --contact-sheet DIR --editors   # contact sheets only, into DIR

Output, all under resources/kictium/:
    kictium-small.svg                 the simplified master used below 32 px (no traces, bevels or shadows, bolder Kt)
    variants/kictium-<id>[-small].svg an editor's icon: the master with its two-letter mark swapped in
    png/kictium-<id>-<size>.png       16, 24, 32, 48, 64, 128, 256 and 512 px (the small form below 32 px)
    png/kictium-splash.png            the 620 x 300 splash
    windows/kictium-<id>.ico          16, 24, 32, 48, 64 and 256 px
    macos/kictium-<id>.icns           16 to 1024 px, PNG encoded

Every <id> is a program's short name, or the KiCad bitmap name without its "icon_" prefix for a tool inside a program
(cmake/BuildSteps/KictiumBitmaps.cmake maps the bitmap names to these). The two-letter marks are set in DejaVu Serif Bold, converted to outlines by Inkscape, because the master's own Kt is
outlines and no font is needed at run time. The manager's mark is the master's own Kt, untouched.
"""

import argparse
import re
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parents[2]
KICTIUM = REPO / "resources" / "kictium"
MASTER = KICTIUM / "kictium-svg11.svg"
SMALL = KICTIUM / "kictium-small.svg"

SIZES = [16, 24, 32, 48, 64, 128, 256, 512]
SMALL_BELOW = 32
ICO_SIZES = [16, 24, 32, 48, 64, 256]
ICNS_ENTRIES = [("icp4", 16), ("icp5", 32), ("icp6", 64), ("ic07", 128), ("ic08", 256), ("ic09", 512), ("ic10", 1024)]
SPLASH_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"

# id (a program's short name, or the KiCad bitmap name without "icon_" for a tool inside one), monogram, what it is.
PROGRAMS = [
    ("kicad", "Kt", "project manager"),
    ("sch", "Sc", "schematic editor"),
    ("libedit", "Sy", "symbol editor"),
    ("pcb", "Pc", "PCB editor"),
    ("modedit", "Fp", "footprint editor"),
    ("gbr", "Gb", "Gerber viewer"),
    ("calc", "Ca", "calculator"),
    ("dws", "Ds", "drawing sheet editor"),
    ("fp", "Fa", "footprint assignment"),
    ("3d", "3d", "3D viewer"),
    ("pcm", "Pm", "plugin and content manager"),
]


def run_inkscape(arguments):
    """Run Inkscape with the session bus cleared, so parallel instances do not crash on it."""
    environment = {"PATH": "/usr/bin:/bin:/usr/local/bin", "HOME": tempfile.gettempdir(), "DBUS_SESSION_BUS_ADDRESS": ""}
    subprocess.run(["inkscape", *arguments], check=True, capture_output=True, env=environment)


def master_glyph_group_span(text):
    """Return (start, end) of the master's <g> that holds the Kt outlines."""
    start = text.index('<g fill="#FFFFFF" filter="url(#letterShadow)">')
    return start, text.index("</g>", start) + len("</g>")


def monogram_outlines(letters):
    """Return an SVG fragment of the letters as outlines, placed where the master's Kt sits.

    Returns (fragment, has_descender): a mark with a descender is drawn smaller so it stays inside the badge.
    """
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "text.svg"
        converted = Path(folder) / "outlines.svg"
        source.write_text(
            '<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="600" viewBox="0 0 1000 600">'
            '<text id="mark" x="100" y="400" font-family="DejaVu Serif" font-weight="bold" font-size="400">'
            f"{letters}</text></svg>"
        )
        run_inkscape(["--export-text-to-path", "--export-plain-svg", "-o", str(converted), str(source)])
        outline_text = converted.read_text()
        listing = subprocess.run(
            ["inkscape", "--query-all", str(converted)], check=True, capture_output=True, text=True
        ).stdout
    path_data = re.findall(r' d="([^"]+)"', outline_text)
    # Inkscape prints "id,x,y,width,height" for every object; the converted text group is the first group.
    boxes = [line.split(",") for line in listing.strip().splitlines()]
    box = next(item for item in boxes if item[0].startswith("mark") or item[0].startswith("g"))
    left, top, width, height = (float(value) for value in box[1:5])

    has_descender = any(letter in "gjpqy" for letter in letters)
    # The Kt of the master occupies x 268..754 and y 358..690 (cap height 332). The dot sits above and right of the
    # mark, so a taller mark stays below y 370.
    box_left, box_right = 280.0, 742.0
    box_top, box_bottom = (370.0, 700.0)
    scale = min((box_right - box_left) / width, (box_bottom - box_top) / height)
    if not has_descender:
        scale = min(scale, 332.0 / 288.0)
    centre_x = (box_left + box_right) / 2
    centre_y = (box_top + box_bottom) / 2 if has_descender else 524.0
    translate_x = centre_x - scale * (left + width / 2)
    translate_y = centre_y - scale * (top + height / 2)
    paths = "".join(f'<path d="{data}"/>' for data in path_data)
    # Inkscape wrote the outlines in the text's own coordinates, so the transform is a plain scale and move.
    fragment = f'<g transform="translate({translate_x:.2f} {translate_y:.2f}) scale({scale:.4f})">{paths}</g>'
    return fragment, has_descender


def full_variant(master_text, letters):
    """The master with its Kt replaced by the given mark."""
    if letters == "Kt":
        return master_text, False
    start, end = master_glyph_group_span(master_text)
    fragment, has_descender = monogram_outlines(letters)
    group = f'<g fill="#FFFFFF" filter="url(#letterShadow)">{fragment}</g>'
    return master_text[:start] + group + master_text[end:], has_descender


def small_variant(master_text, letters):
    """The simplified small-size icon: hexagon, badge, a bolder mark and the dot, with no traces or shadows."""
    outer = re.search(r'<clipPath id="outerHexClip">\s*<path d="([^"]+)"', master_text).group(1)
    inner = re.search(r'<clipPath id="innerHexClip">\s*<path d="([^"]+)"', master_text).group(1)
    if letters == "Kt":
        start, end = master_glyph_group_span(master_text)
        glyphs = "".join(re.findall(r'<path d="[^"]+"\s*/>', master_text[start:end]))
        grow = 1.12
        mark = f'<g transform="translate(512 540) scale({grow}) translate(-511 -527)">{glyphs}</g>'
        has_descender = False
    else:
        mark, has_descender = monogram_outlines(letters)
        mark = f'<g transform="translate(512 524) scale(1.1) translate(-512 -524)">{mark}</g>'
        if has_descender:
            mark = mark.replace("scale(1.1)", "scale(1.04)")
    stroke = "34" if letters == "Kt" else "26"
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="100 40 824 944" width="824" height="944" role="img">
  <title>Kictium App Icon, small sizes</title>
  <desc>Simplified Kictium icon for sizes below 32 px: the gold hexagon, the blue badge, a bolder mark and the orange dot, with no circuit traces, bevels or shadows.</desc>
  <defs>
    <linearGradient id="gold" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0" stop-color="#F3D27A"/><stop offset="1" stop-color="#B8892B"/>
    </linearGradient>
    <linearGradient id="blue" x1="18%" y1="10%" x2="82%" y2="92%">
      <stop offset="0" stop-color="#3556D6"/><stop offset="1" stop-color="#1C2F8F"/>
    </linearGradient>
  </defs>
  <path d="{outer}" fill="url(#gold)"/>
  <!-- The badge: the master's inner hexagon, grown about the center so the gold rim is thinner. -->
  <path d="{inner}" fill="url(#blue)" transform="translate(512 512) scale(1.1) translate(-512 -512)"/>
  <!-- The mark, grown and stroked so its stems are bolder. -->
  <g fill="#FFFFFF" stroke="#FFFFFF" stroke-width="{stroke}" stroke-linejoin="round">{mark}</g>
  <circle cx="722" cy="262" r="84" fill="#182766"/>
  <circle cx="722" cy="262" r="68" fill="#FF8A1F"/>
</svg>
""", has_descender


def render_png(svg_path, size, output):
    output.parent.mkdir(parents=True, exist_ok=True)
    run_inkscape(["--export-type=png", "-w", str(size), "-h", str(size), "-o", str(output), str(svg_path)])
    # The small art is not square, so Inkscape keeps its aspect: pad onto a square transparent canvas.
    image = Image.open(output).convert("RGBA")
    if image.size != (size, size):
        canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        image.thumbnail((size, size), Image.LANCZOS)
        canvas.paste(image, ((size - image.width) // 2, (size - image.height) // 2), image)
        image = canvas
    image.save(output, optimize=True)


def square_small_svg(text):
    """Give the small art a square viewBox, so it renders square at every size."""
    return text.replace('viewBox="100 40 824 944" width="824" height="944"', 'viewBox="40 40 944 944" width="944" height="944"')


def png_bytes(path):
    return Path(path).read_bytes()


def write_ico(output, pngs_by_size):
    """A Windows .ico made of PNG-encoded images."""
    output.parent.mkdir(parents=True, exist_ok=True)
    sizes = sorted(pngs_by_size)
    header = struct.pack("<HHH", 0, 1, len(sizes))
    directory = b""
    body = b""
    offset = 6 + 16 * len(sizes)
    for size in sizes:
        data = pngs_by_size[size]
        directory += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset + len(body))
        body += data
    output.write_bytes(header + directory + body)


def write_icns(output, pngs_by_type):
    """A macOS .icns made of PNG-encoded entries."""
    output.parent.mkdir(parents=True, exist_ok=True)
    body = b"".join(code.encode() + struct.pack(">I", 8 + len(data)) + data for code, data in pngs_by_type)
    output.write_bytes(b"icns" + struct.pack(">I", 8 + len(body)) + body)


def make_splash(output, icon_png):
    """The 620 x 300 splash: the icon and the name on the badge blue, with faint circuit traces."""
    width, height = 620, 300
    image = Image.new("RGB", (width, height))
    pixels = image.load()
    for y in range(height):
        for x in range(width):
            mix = (x / width * 0.5 + y / height * 0.5)
            pixels[x, y] = (int(22 + 20 * mix), int(36 + 28 * mix), int(104 + 60 * mix))
    traces = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(traces)
    colour = (110, 143, 247, 46)
    for points in (
        [(0, 60), (90, 60), (140, 20), (260, 20)],
        [(0, 240), (70, 240), (120, 280), (230, 280)],
        [(620, 70), (540, 70), (500, 30), (400, 30)],
        [(620, 235), (560, 235), (520, 270), (430, 270)],
    ):
        draw.line(points, fill=colour, width=5, joint="curve")
        x, y = points[-1]
        draw.ellipse((x - 9, y - 9, x + 9, y + 9), outline=colour, width=4)
    image = Image.alpha_composite(image.convert("RGBA"), traces)
    icon = Image.open(icon_png).convert("RGBA").resize((220, 220), Image.LANCZOS)
    image.alpha_composite(icon, (60, 40))
    draw = ImageDraw.Draw(image)
    # The wordmark starts right of the icon and must end as far from the right edge as the icon is from the left.
    margin, text_left = 60, 296
    size = 62
    font = ImageFont.truetype(SPLASH_FONT, size)
    while text_left + font.getbbox("Kictium", anchor="lm")[2] > width - margin:
        size -= 1
        font = ImageFont.truetype(SPLASH_FONT, size)
    draw.text((text_left, 150), "Kictium", font=font, fill=(255, 255, 255, 255), anchor="lm")
    image.convert("RGB").save(output, optimize=True)


def contact_sheet(output, ids, png_folder, sizes):
    """Every icon at the given sizes, on a light row and a dark row."""
    cell = 40
    label_width = 150
    programs = {identifier: (letters, name) for identifier, letters, name in PROGRAMS}
    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 15)
    column_widths = [size + 2 * cell // 2 for size in sizes]
    sheet_width = label_width + sum(column_widths) * 2 + 20
    row_heights = [max(sizes) + 20] * len(ids)
    sheet = Image.new("RGB", (sheet_width, sum(row_heights) + 40), (255, 255, 255))
    draw = ImageDraw.Draw(sheet)
    half = label_width + sum(column_widths)
    draw.rectangle((half, 0, sheet_width, sheet.height), fill=(32, 34, 40))
    draw.text((label_width + 5, 10), "on light", font=font, fill=(0, 0, 0))
    draw.text((half + 5, 10), "on dark", font=font, fill=(235, 235, 235))
    y = 40
    for index, identifier in enumerate(ids):
        letters, name = programs[identifier]
        draw.text((8, y + max(sizes) // 2 - 10), f"{letters}  {name}", font=font, fill=(0, 0, 0))
        for origin in (label_width, half):
            x = origin
            for size, width in zip(sizes, column_widths):
                icon = Image.open(png_folder / f"kictium-{identifier}-{size}.png").convert("RGBA")
                sheet.paste(icon, (x + cell // 2, y + (max(sizes) - size) // 2), icon)
                x += width
        y += row_heights[index]
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output)


def build(identifiers, contact_sheet_folder=None):
    master_text = MASTER.read_text()
    variants_folder = KICTIUM / "variants"
    png_folder = KICTIUM / "png"
    if contact_sheet_folder is not None:
        # Contact sheets render into a scratch folder and leave the repository alone.
        png_folder = contact_sheet_folder / "png"
        variants_folder = contact_sheet_folder / "variants"
    variants_folder.mkdir(parents=True, exist_ok=True)
    png_folder.mkdir(parents=True, exist_ok=True)
    jobs = []
    for identifier, letters, _ in PROGRAMS:
        if identifier not in identifiers:
            continue
        full_text, _ = full_variant(master_text, letters)
        small_text, _ = small_variant(master_text, letters)
        small_text = square_small_svg(small_text)
        if identifier == "kicad":
            full_path = MASTER
            small_path = SMALL
            if contact_sheet_folder is None:
                SMALL.write_text(small_text)
            else:
                small_path = variants_folder / f"kictium-{identifier}-small.svg"
                small_path.write_text(small_text)
        else:
            full_path = variants_folder / f"kictium-{identifier}.svg"
            small_path = variants_folder / f"kictium-{identifier}-small.svg"
            full_path.write_text(full_text)
            small_path.write_text(small_text)
        for size in SIZES + [1024]:
            if size == 1024 and contact_sheet_folder is not None:
                continue
            source = small_path if size < SMALL_BELOW else full_path
            jobs.append((source, size, png_folder / f"kictium-{identifier}-{size}.png"))
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(lambda job: render_png(*job), jobs))
    if contact_sheet_folder is not None:
        return png_folder
    for identifier, _, _ in PROGRAMS:
        if identifier not in identifiers:
            continue
        write_ico(
            KICTIUM / "windows" / f"kictium-{identifier}.ico",
            {size: png_bytes(png_folder / f"kictium-{identifier}-{size}.png") for size in ICO_SIZES},
        )
        write_icns(
            KICTIUM / "macos" / f"kictium-{identifier}.icns",
            [(code, png_bytes(png_folder / f"kictium-{identifier}-{size}.png")) for code, size in ICNS_ENTRIES],
        )
        # The 1024 px render exists only to feed the .icns.
        (png_folder / f"kictium-{identifier}-1024.png").unlink()
    if "kicad" in identifiers:
        make_splash(png_folder / "kictium-splash.png", png_folder / "kictium-kicad-256.png")
    return png_folder


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--editors", action="store_true", help="also make every editor's variant")
    parser.add_argument("--contact-sheet", type=Path, metavar="DIR", help="render only into DIR and write its sheets")
    arguments = parser.parse_args()
    identifiers = [identifier for identifier, _, _ in PROGRAMS]
    if not arguments.editors:
        identifiers = ["kicad"]
    if arguments.contact_sheet is None:
        build(identifiers)
        return 0
    folder = arguments.contact_sheet.resolve()
    png_folder = build(identifiers, folder)
    contact_sheet(folder / "contact-sheet-final.png", identifiers, png_folder, [256, 48, 24, 16])
    contact_sheet(folder / "contact-sheet.png", identifiers[:1], png_folder, [512, 256, 128, 64, 48, 32, 24, 16])
    return 0


if __name__ == "__main__":
    sys.exit(main())
