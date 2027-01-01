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

"""`sch upgrade` keeps what the format it writes no longer holds in the schematic (#1316)."""

import json
from pathlib import Path

import utils
from conftest import KiTestFixture


def make_schematic( folder: Path ) -> Path:
    folder.mkdir()
    path = folder / "top.kicad_sch"
    path.write_text( '(kicad_sch (version 20250114) (generator "eeschema") (uuid "11111111-1111-1111-1111-111111111111")'
                     ' (paper "A4")\n  (bus_alias "above" (members "A"))\n)\n', encoding="utf-8" )
    return path


def upgrade( path: Path ):
    return utils.run_and_capture( [utils.kicad_cli(), "sch", "upgrade", str( path )] )


def test_sch_upgrade_moves_bus_aliases_to_the_project( kitest: KiTestFixture, tmp_path: Path ):
    path = make_schematic( tmp_path / "project" )
    project = path.with_suffix( ".kicad_pro" )
    project.write_text( "{}\n", encoding="utf-8" )

    stdout, stderr, exitcode = upgrade( path )

    assert exitcode == 0, stdout + stderr
    assert json.loads( project.read_text( encoding="utf-8" ) )["schematic"]["bus_aliases"] == { "above": ["A"] }


def test_sch_upgrade_keeps_bus_aliases_without_a_project( kitest: KiTestFixture, tmp_path: Path ):
    path = make_schematic( tmp_path / "project" )
    before = path.read_bytes()

    stdout, stderr, exitcode = upgrade( path )

    assert exitcode != 0
    assert "bus aliases" in stdout + stderr
    assert path.read_bytes() == before
