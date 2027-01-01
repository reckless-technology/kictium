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

"""Footprints which differ only in which pad has which number do not share a package in a fabrication export."""

import xml.etree.ElementTree as ET
from pathlib import Path

import utils

# U1 has pad 1 at the footprint's origin and pad 2 4 mm to its right; U2, of the same library footprint, the reverse
BOARD = """(kicad_pcb (version 20241229) (generator "pcbnew") (generator_version "9.0")
  (general (thickness 1.6))
  (paper "A4")
  (layers (0 "F.Cu" signal) (2 "B.Cu" signal) (25 "Edge.Cuts" user))
  (footprint "library:two_pads" (layer "F.Cu") (at 20 20)
    (property "Reference" "U1" (at 0 -3) (layer "F.Cu"))
    (pad "1" smd rect (at 0 0) (size 1 1) (layers "F.Cu"))
    (pad "2" smd rect (at 4 0) (size 2 2) (layers "F.Cu")))
  (footprint "library:two_pads" (layer "F.Cu") (at 40 20)
    (property "Reference" "U2" (at 0 -3) (layer "F.Cu"))
    (pad "2" smd rect (at 0 0) (size 1 1) (layers "F.Cu"))
    (pad "1" smd rect (at 4 0) (size 2 2) (layers "F.Cu")))
)
"""

NEAR_PIN = {"U1": "1", "U2": "2"}


def export(kitest, format_name: str, output: Path, *options: str):
    board = Path(kitest.get_output_path("renumbered/")) / "renumbered.kicad_pcb"
    board.write_text(BOARD)

    command = [utils.kicad_cli(), "pcb", "export", format_name, *options, "-o", str(output), str(board)]
    stdout, stderr, exitcode = utils.run_and_capture(command)
    assert exitcode == 0, stdout + stderr


def test_ipc2581(kitest):
    output = Path(kitest.get_output_path("ipc2581/")) / "out.xml"
    export(kitest, "ipc2581", output)

    root = ET.parse(output).getroot()
    namespace = root.tag[: root.tag.index("}") + 1]
    near = {}

    for package in root.iter(namespace + "Package"):
        for pin in package.iter(namespace + "Pin"):
            if float(pin.find(namespace + "Location").get("x")) == 0.0:
                near[package.get("name")] = pin.get("number")

    components = {c.get("refDes"): near[c.get("packageRef")] for c in root.iter(namespace + "Component")}
    assert components == NEAR_PIN


def test_odb(kitest):
    output = Path(kitest.get_output_path("odb/"))
    export(kitest, "odb", output, "--compression", "none")

    # The packages in file order, each with the number of the pin at its origin
    near = []

    for line in next(output.glob("steps/*/eda/data")).read_text().splitlines():
        fields = line.split()

        if fields and fields[0] == "PKG":
            near.append(None)
        elif fields and fields[0] == "PIN" and float(fields[3]) == 0.0:
            near[-1] = fields[1]

    # A CMP record is "CMP <package> <x> <y> <rotation> <mirror> <reference> ..."
    components = {}

    for line in next(output.glob("steps/*/layers/comp_+_top/components")).read_text().splitlines():
        fields = line.split()

        if fields and fields[0] == "CMP":
            components[fields[6]] = near[int(fields[1])]

    assert components == NEAR_PIN
