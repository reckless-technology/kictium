#!/usr/bin/env python3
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

"""Make the Kictium Standard 2D and Kictium Transparent 2D color themes.

The two built-in themes of the Altium-style behavior that mirrors Altium Designer's keys and views. Both use Altium's
default 2D layer palette on a black canvas: top copper red, bottom copper blue, the overlay yellow, the keep-out and
the first mechanical layer magenta, and so on. They differ in two places only: the Transparent theme draws the
silkscreen at Altium's overlay transparency (alpha 0.85) and the board outline at its keep-out transparency (0.80),
where the Standard theme draws everything opaque. The object opacities of the two views (tracks, vias, pads, zones
and shapes) are not part of a theme; they are set beside it when the preset is chosen. The schematic colors are those
of the classic sheet (a white sheet, dark-blue wires, blue parts and dark-red labels). Any other theme stays selectable
in Preferences > Colors.

The mapping of each Altium layer onto KiCad's layers is board_colors() below, which marks the places where KiCad has
no counterpart. The presets are described in docs/reckless/altium-style.md#pcb-views, and the mapping as it was first
written (#178) in docs/reckless/altium-style-history.md#pcb-views-history.

    kictium_2d_color_themes.py --json-dir common/settings   # write both themes
    kictium_2d_color_themes.py --check-dir common/settings  # fail if either file is stale
    kictium_2d_color_themes.py --table                      # print the contrast table of the Standard theme

Contrast is WCAG 2 relative luminance: (L1 + 0.05) / (L2 + 0.05), a translucent color first composited over its canvas.
Altium's own pure blue and dark colors are low against the black canvas (the bottom blue is 1.4:1); they are used as
Altium draws them, and the table shows each.
"""

import argparse
import json
import os
import sys

# (red, green, blue) in 0..255, or (red, green, blue, alpha) with alpha in 0..1.

BOARD_CANVAS = (0, 0, 0)
SCHEMATIC_CANVAS = (255, 255, 255)

WHITE = (255, 255, 255)
RED = (255, 0, 0)
YELLOW = (255, 255, 0)
MAGENTA = (255, 0, 255)
GREEN = (0, 200, 0)
CYAN = (0, 200, 200)
ORANGE = (255, 153, 0)

# Altium's default palette (Altium Designer 21.7.2, read from its default 2D view configuration), as RGB.
ALTIUM_TOP_COPPER = (0xFF, 0x00, 0x00)
ALTIUM_BOTTOM_COPPER = (0x00, 0x00, 0xFF)
# Mid layers 1 to 8 in stack order. KiCad's inner copper layers beyond the eighth repeat them from the first.
ALTIUM_MID_LAYERS = [
    (0xBC, 0x8E, 0x00),
    (0x70, 0xDB, 0xFA),
    (0x00, 0xCC, 0x66),
    (0x99, 0x66, 0xFF),
    (0x00, 0xFF, 0xFF),
    (0x80, 0x00, 0x80),
    (0xFF, 0x00, 0xFF),
    (0x80, 0x80, 0x00),
]
# Internal planes 1 and 2 are recorded for the design note: KiCad has no plane layers.
ALTIUM_INTERNAL_PLANES = [(0x00, 0x80, 0x00), (0x80, 0x00, 0x00)]
ALTIUM_TOP_OVERLAY = (0xFF, 0xFF, 0x00)
ALTIUM_BOTTOM_OVERLAY = (0x80, 0x80, 0x00)
ALTIUM_TOP_PASTE = (0x80, 0x80, 0x80)
ALTIUM_BOTTOM_PASTE = (0x80, 0x00, 0x00)
ALTIUM_TOP_SOLDER = (0x80, 0x00, 0x80)
ALTIUM_BOTTOM_SOLDER = (0xFF, 0x00, 0xFF)
ALTIUM_MECHANICAL_1 = (0xFF, 0x00, 0xFF)
ALTIUM_MECHANICAL_2 = (0x80, 0x00, 0x80)
ALTIUM_DRILL_DRAWING = (0xFF, 0x00, 0x2A)
ALTIUM_DRILL_GUIDE = (0x80, 0x00, 0x00)
ALTIUM_KEEP_OUT = (0xFF, 0x00, 0xFF)
ALTIUM_MULTI_LAYER = (0xC0, 0xC0, 0xC0)
ALTIUM_PAD_HOLES = (0x00, 0x91, 0x90)
ALTIUM_VIA_HOLES = (0x81, 0x62, 0x00)

# The hole colors the themes use: Altium's, darkened with their hues kept (#199, read by luminance). The via hole is
# darker than the pad hole, by at least 1.5:1 (#471, so the two are told apart by luminance, not hue); each hole
# is at least 3:1 against the ring it sits on, as drawn at the presets' 0.80 object opacity (docs/reckless/altium-style.md)
PAD_HOLES = (0, 72, 72)
VIA_HOLES = (29, 22, 0)
ALTIUM_CONNECTION_LINES = (0x9E, 0xA1, 0x75)
ALTIUM_SELECTION = (0xFF, 0xFF, 0xFF)
ALTIUM_DRC_ERROR = (0x00, 0xFF, 0x00)
ALTIUM_DRC_WAIVED = (0xB0, 0xE0, 0x20)
ALTIUM_BOARD_AREA = (0x00, 0x00, 0x00)
ALTIUM_GRID_FINE = (0x4D, 0x4D, 0x5C)
ALTIUM_GRID_COARSE = (0x91, 0x8D, 0x90)
ALTIUM_ORIGIN_AND_SNAP = (0xFF, 0xFF, 0xFF)

# Altium's overlay and keep-out transparency in its Transparent 2D view (1.00 is opaque)
OVERLAY_ALPHA = 0.85
KEEP_OUT_ALPHA = 0.80

# A mask layer in KiCad is the openings drawn over the copper, not a covering, so it stays half transparent in both
# themes where Altium draws its solder layers as overlays.
MASK_ALPHA = 0.5

# Carried over from the Altium classic theme, which this replaces: KiCad layers and markers with no Altium counterpart.
# The blue is the classic bottom blue, lifted to 4.5:1 on the black canvas, as it stood.
LIFTED_BLUE = (51, 102, 255)
FABRICATION_FRONT = (255, 128, 0)
FABRICATION_BACK = (190, 100, 30)
COURTYARD_FRONT = CYAN
COURTYARD_BACK = (0, 150, 170)
ADHESIVE_FRONT = (160, 160, 255)
ADHESIVE_BACK = (110, 110, 200)

# User layers repeat these four looks.
USER_LAYERS = [(200, 200, 200), (128, 160, 255), (0, 255, 0), (255, 153, 0)]

GERBER_LAYERS = [RED, LIFTED_BLUE, YELLOW, GREEN, MAGENTA, CYAN, ORANGE, (200, 200, 200)]

# The schematic's colors are the classic sheet's. KiCad draws a power port in the symbol's outline color: there is no
# separate color for it, so its blue is the part blue.
SCHEMATIC = {
    "background": (255, 255, 255),
    "wire": (0, 0, 128),
    "bus": (0, 0, 128),
    "bus_junction": (0, 0, 128),
    "junction": (0, 0, 128),
    "label_local": (128, 0, 0),
    "label_global": (128, 0, 0),
    "label_hier": (128, 0, 0),
    "netclass_flag": (255, 0, 0),
    "pin": (0, 0, 0),
    "pin_name": (0, 0, 0),
    "pin_number": (0, 0, 0),
    "component_outline": (0, 0, 255),
    "component_body": (255, 255, 176),
    "reference": (0, 0, 128),
    "value": (0, 0, 128),
    "fields": (0, 0, 128),
    "sheet": (128, 0, 0),
    "sheet_background": (128, 255, 128, 1.0),
    "sheet_filename": (0, 0, 128),
    "sheet_name": (0, 0, 128),
    "sheet_fields": (0, 0, 128),
    "sheet_label": (128, 0, 0),
    "note": (0, 0, 128),
    "note_background": (0, 0, 0, 0.0),
    "private_note": (0, 0, 128),
    "no_connect": (255, 0, 0),
    "worksheet": (0, 0, 0),
    "page_limits": (181, 181, 181),
    "hidden": (132, 132, 132),
    "grid": (204, 204, 204),
    "grid_axes": (0, 0, 132),
    "anchor": (0, 0, 255),
    "aux_items": (0, 0, 0),
    "erc_error": (230, 9, 13, 0.8),
    "erc_warning": (209, 146, 0, 0.8),
    "dnp_marker": (220, 9, 13, 0.906),
    "excluded_from_sim": (0, 0, 0, 0.157),
    "shadow": (199, 235, 255, 0.8),
    "cursor": (0, 0, 0),
    "hovered": (0, 0, 255),
    "brightened": (255, 0, 255),
    "op_voltages": (132, 0, 50),
    "op_currents": (224, 0, 12),
    "rule_area": (255, 0, 0, 0.8),
    "drag_net_collision": (128, 0, 0, 0.8),
    "erc_exclusion": (194, 194, 194, 0.8),
}


def with_alpha(color, alpha):
    return tuple(color[:3]) + (alpha,)


def board_colors(is_transparent):
    """The PCB colors of one theme. Only the silkscreen and the board outline differ between the two."""
    silkscreen_alpha = OVERLAY_ALPHA if is_transparent else 1.0
    outline_alpha = KEEP_OUT_ALPHA if is_transparent else 1.0

    colors = {
        "background": ALTIUM_BOARD_AREA,
        "grid": ALTIUM_GRID_COARSE,
        "grid_axes": ALTIUM_ORIGIN_AND_SNAP,
        "subgrids": ALTIUM_GRID_FINE,
        "page_limits": (90, 90, 90),
        "worksheet": (200, 200, 200),
        "cursor": WHITE,
        "aux_items": ALTIUM_SELECTION,
        "anchor": ALTIUM_ORIGIN_AND_SNAP,
        "points": ALTIUM_ORIGIN_AND_SNAP,
        "outline_area": (90, 90, 90, 0.5),
        # Altium draws no shadow over a locked primitive. KiCad's white wash would lighten a locked footprint's overlay
        # (a bottom overlay over a pour came out as #A9A35C instead of #7B7205) and put a pale box behind its text.
        "locked_shadow": (255, 255, 255, 0.0),
        "conflicts_shadow": (255, 64, 64, 0.5),
        "constraint_shadow": LIFTED_BLUE + (0.5,),
        "constraint_under": LIFTED_BLUE + (0.9,),
        "constraint_well": GREEN + (0.9,),
        "constraint_over": (255, 64, 64, 0.9),
        "drc_error": with_alpha(ALTIUM_DRC_ERROR, 0.8),
        "drc_warning": (255, 215, 0, 0.8),
        "drc_exclusion": with_alpha(ALTIUM_DRC_WAIVED, 0.8),
        "drc_highlighted": ALTIUM_SELECTION,
        "ratsnest": ALTIUM_CONNECTION_LINES,
        # Altium's Multi-Layer: the color of a through-hole pad and of a through via (#199). A theme that does not name
        # it keeps the copper layers' colors for them, and keeps the hole in the board color.
        "multi_layer": ALTIUM_MULTI_LAYER,
        "pad_plated_hole": PAD_HOLES,
        "plated_hole": PAD_HOLES,
        "via_hole": VIA_HOLES,
        "via_hole_walls": ALTIUM_MULTI_LAYER,
        "track_net_names": (255, 255, 255, 0.7),
        "pad_net_names": (255, 255, 255, 0.9),
        "via_net_names": (0, 0, 0, 0.9),
        "via_stitching": GREEN,
        "f_silks": with_alpha(ALTIUM_TOP_OVERLAY, silkscreen_alpha),
        "b_silks": with_alpha(ALTIUM_BOTTOM_OVERLAY, silkscreen_alpha),
        "f_mask": with_alpha(ALTIUM_TOP_SOLDER, MASK_ALPHA),
        "b_mask": with_alpha(ALTIUM_BOTTOM_SOLDER, MASK_ALPHA),
        "f_paste": ALTIUM_TOP_PASTE,
        "b_paste": ALTIUM_BOTTOM_PASTE,
        "f_adhes": ADHESIVE_FRONT,
        "b_adhes": ADHESIVE_BACK,
        "f_fab": FABRICATION_FRONT,
        "b_fab": FABRICATION_BACK,
        "f_crtyd": COURTYARD_FRONT,
        "b_crtyd": COURTYARD_BACK,
        "edge_cuts": with_alpha(ALTIUM_KEEP_OUT, outline_alpha),
        "margin": ALTIUM_MECHANICAL_2,
        "dwgs_user": ALTIUM_MECHANICAL_1,
        "cmts_user": ALTIUM_MECHANICAL_2,
        "eco1_user": ALTIUM_DRILL_DRAWING,
        "eco2_user": ALTIUM_DRILL_GUIDE,
    }

    for index in range(1, 46):
        colors["user_%d" % index] = USER_LAYERS[(index - 1) % len(USER_LAYERS)]

    return colors


def copper_colors():
    """Top, the thirty inner layers in order (cycling Altium's eight mid layers), and bottom copper."""
    colors = [ALTIUM_TOP_COPPER]
    colors += [ALTIUM_MID_LAYERS[index % len(ALTIUM_MID_LAYERS)] for index in range(30)]
    colors.append(ALTIUM_BOTTOM_COPPER)
    return colors


def css(color):
    red, green, blue = color[:3]

    if len(color) == 3 or color[3] >= 1.0:
        return "rgb(%d, %d, %d)" % (red, green, blue)

    return "rgba(%d, %d, %d, %.3f)" % (red, green, blue, color[3])


THEMES = {
    "kictium_standard_2d_color_theme.json": ("Kictium Standard 2D", False),
    "kictium_transparent_2d_color_theme.json": ("Kictium Transparent 2D", True),
}


def build_json(name, is_transparent):
    board = {key: css(value) for key, value in board_colors(is_transparent).items()}
    copper = copper_colors()
    board["copper"] = {"f": css(copper[0])}

    for index in range(1, 31):
        board["copper"]["in%d" % index] = css(copper[index])

    board["copper"]["b"] = css(copper[31])

    schematic = {"override_item_colors": False}
    schematic.update({key: css(value) for key, value in SCHEMATIC.items()})

    gerbview = {
        "background": css(BOARD_CANVAS),
        "grid": css((90, 90, 90)),
        "axes": css((200, 200, 200)),
        "dcodes": css(WHITE),
        "negative_objects": css((90, 90, 90)),
        "worksheet": css((200, 200, 200)),
        "page_limits": css((90, 90, 90)),
        "layers": [css(GERBER_LAYERS[index % len(GERBER_LAYERS)]) for index in range(64)],
    }

    return {
        "meta": {"name": name, "version": 6},
        "schematic": schematic,
        "board": board,
        "gerbview": gerbview,
    }


def render_json(file_name):
    name, is_transparent = THEMES[file_name]
    return json.dumps(build_json(name, is_transparent), indent=2) + "\n"


def luminance(color):
    def linear(channel):
        channel /= 255.0
        return channel / 12.92 if channel <= 0.04045 else ((channel + 0.055) / 1.055) ** 2.4

    red, green, blue = (linear(channel) for channel in color[:3])
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def composite(color, canvas):
    alpha = color[3] if len(color) == 4 else 1.0
    return tuple(c * alpha + u * (1 - alpha) for c, u in zip(color[:3], canvas))


def contrast(color, canvas):
    high, low = sorted((luminance(composite(color, canvas)), luminance(canvas)), reverse=True)
    return (high + 0.05) / (low + 0.05)


def render_table():
    lines = ["Contrast against the canvas (WCAG 2), translucent colors composited over it.", ""]

    lines.append("PCB on black (Transparent theme's alphas):")
    for key, value in board_colors(True).items():
        lines.append("  board.%-18s %-26s %.2f" % (key, css(value), contrast(value, BOARD_CANVAS)))

    names = ["copper.f"] + ["copper.in%d" % index for index in range(1, 9)] + ["copper.b"]
    colors = [ALTIUM_TOP_COPPER] + ALTIUM_MID_LAYERS + [ALTIUM_BOTTOM_COPPER]

    for name, value in zip(names, colors):
        lines.append("  board.%-18s %-26s %.2f" % (name, css(value), contrast(value, BOARD_CANVAS)))

    lines += ["", "Multi-Layer against what it is drawn beside (WCAG 2 luminance ratio, #199):"]
    for name, value in [("pad holes", PAD_HOLES), ("via holes", VIA_HOLES),
                        ("top copper", ALTIUM_TOP_COPPER), ("bottom copper", ALTIUM_BOTTOM_COPPER),
                        ("board area", ALTIUM_BOARD_AREA)]:
        lines.append("  multi_layer / %-14s %.2f" % (name, contrast(ALTIUM_MULTI_LAYER, value)))

    lines += ["", "Schematic on white:"]
    for key, value in SCHEMATIC.items():
        lines.append("  schematic.%-18s %-26s %.2f" % (key, css(value), contrast(value, SCHEMATIC_CANVAS)))

    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--json-dir", help="write both themes into this directory")
    parser.add_argument("--check-dir", help="fail if either theme file in this directory differs from what is made")
    parser.add_argument("--table", action="store_true", help="print the contrast table")
    arguments = parser.parse_args()

    if arguments.json_dir:
        for file_name in THEMES:
            with open(os.path.join(arguments.json_dir, file_name), "w", encoding="utf-8", newline="\n") as stream:
                stream.write(render_json(file_name))

    if arguments.check_dir:
        for file_name in THEMES:
            path = os.path.join(arguments.check_dir, file_name)

            with open(path, encoding="utf-8") as stream:
                if stream.read() != render_json(file_name):
                    print("%s is stale: run %s --json-dir %s" % (path, sys.argv[0], arguments.check_dir))
                    return 1

    if arguments.table:
        sys.stdout.write(render_table())

    return 0


if __name__ == "__main__":
    sys.exit(main())
