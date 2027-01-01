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
"""
What is pasted into the footprint editor arrives in the footprint, whatever it is, or the editor says that it did not
(#1218). Two clipboards are pasted into the demo library's RV2X4, each followed by a save, and the file is read back:

- a footprint's contents, as the footprint editor itself copies them: a line and a point;
- a board's contents, as the PCB editor copies them: a line, a point, a zone and an image, which a footprint can hold,
  and a track and a via, which it cannot. The editor says that those two were left out.
"""

import os
import re
import shutil
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor
from ui_common.held_input import send

CANVAS_POINT = ( 800, 520 )

# The tool's name in the status bar
TOOL_NAME = ( 1210, 978, 80, 22 )

# The top of the canvas, right of the footprint's tab, where the information bar opens
INFO_BAR = ( 300, 97, 600, 18 )

PNG = ( 'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGNgYPgPAAEDAQAIicLsAAAAAElFTkSuQmCC' )

LINE = ( '(%s (start 0 0) (end 3 0) (stroke (width 0.2) (type solid)) (layer "F.SilkS")'
         ' (uuid "11111111-1111-4111-8111-11111111111%d"))' )
POINT = '(point (at 1 2) (size 0.5) (layer "F.SilkS") (uuid "22222222-2222-4222-8222-22222222222%d"))'

FOOTPRINT_CLIP = ( '(footprint "clipboard:part" (layer "F.Cu") %s %s)'
                   % ( LINE % ( 'fp_line', 1 ), POINT % 1 ) )

BOARD_CLIP = '''(kicad_pcb (version 20241229) (generator "pcbnew") (generator_version "9.0")
  (layers (0 "F.Cu" signal) (2 "B.Cu" signal) (5 "F.SilkS" user "F.Silkscreen") (25 "Edge.Cuts" user))
  %s
  %s
  (zone (net 0) (net_name "") (layer "F.Cu") (uuid "33333333-3333-4333-8333-333333333333") (hatch edge 0.5)
    (connect_pads (clearance 0.5)) (min_thickness 0.25) (filled_areas_thickness no)
    (fill (thermal_gap 0.5) (thermal_bridge_width 0.5))
    (polygon (pts (xy 0 0) (xy 3 0) (xy 3 3) (xy 0 3))))
  (image (at 1 1) (layer "F.SilkS") (data "%s") (uuid "44444444-4444-4444-8444-444444444444"))
  (segment (start 0 0) (end 2 0) (width 0.2) (layer "F.Cu") (net 0) (uuid "55555555-5555-4555-8555-555555555555"))
  (via (at 2 2) (size 0.6) (drill 0.3) (layers "F.Cu" "B.Cu") (net 0) (uuid "66666666-6666-4666-8666-666666666666"))
)''' % ( LINE % ( 'gr_line', 2 ), POINT % 2, PNG )

# Only what a footprint cannot hold
TRACK_CLIP = '''(kicad_pcb (version 20241229) (generator "pcbnew") (generator_version "9.0")
  (layers (0 "F.Cu" signal) (2 "B.Cu" signal))
  (segment (start 0 0) (end 2 0) (width 0.2) (layer "F.Cu") (net 0) (uuid "77777777-7777-4777-8777-777777777777"))
)'''

KINDS = ( 'fp_line', 'point', 'zone', 'image' )


def case( session, arguments ):
    if not shutil.which( 'xclip' ):
        raise harness.Skip( 'xclip is missing, so nothing can be put on the clipboard' )

    editor.open_footprint_editor( session )
    session.click( *editor.FOOTPRINT_ROWS['RV2X4'] )
    session.wait_idle()
    session.click( 110, 771 )
    session.wait_idle()

    path = os.path.join( session.project_directory, 'libs', 'pic_programmer_fp.pretty', 'RV2X4.kicad_mod' )

    def counts():
        with open( path, 'r' ) as handle:
            text = handle.read()

        return { kind: len( re.findall( r'\(%s\s' % kind, text ) ) for kind in KINDS }

    def set_clipboard( text ):
        subprocess.run( [ 'xclip', '-selection', 'clipboard', '-i' ], input = text.encode(), env = session.env,
                        stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL, check = True, timeout = 30 )

    def paste( clip ):
        set_clipboard( clip )
        bar = session.capture( 'before_paste', INFO_BAR )
        session.move( *CANVAS_POINT )
        session.wait_idle()
        tool = session.capture( 'before_move', TOOL_NAME )
        session.key( 'ctrl+v' )
        # What is pasted follows the pointer until a click: the editor is not idle meanwhile, and the status bar says
        # Move
        session.wait_for_change( TOOL_NAME, tool, 60 )
        send( session, 'click', '1' )
        session.wait_idle()
        return bar

    def save():
        replaced = os.stat( path ).st_ino, os.stat( path ).st_mtime_ns
        session.key( 'ctrl+s' )
        harness.wait_for( lambda: ( os.stat( path ).st_ino, os.stat( path ).st_mtime_ns ) != replaced, 30,
                          'the footprint to be saved' )
        session.wait_idle()

    def check_added( before, expected, what ):
        after = counts()
        added = { kind: after[kind] - before[kind] for kind in KINDS }
        session.check( added == expected, '%s added %s' % ( what, added ) )

    # A track alone: nothing to place, so nothing goes on the pointer, and the editor must still say so
    set_clipboard( TRACK_CLIP )
    bar = session.capture( 'before_track', INFO_BAR )
    session.key( 'ctrl+v' )
    session.wait_idle()
    session.check( session.pictures_differ( bar, session.capture( 'after_track', INFO_BAR ) ),
                   'nothing said that the only item, a track, was not pasted' )

    before = counts()
    paste( FOOTPRINT_CLIP )
    save()
    check_added( before, { 'fp_line': 1, 'point': 1, 'zone': 0, 'image': 0 }, 'a footprint paste' )

    before = counts()
    bar = paste( BOARD_CLIP )
    session.check( session.pictures_differ( bar, session.capture( 'after_paste', INFO_BAR ) ),
                   'nothing said that the track and the via were left out' )
    save()
    check_added( before, { 'fp_line': 1, 'point': 1, 'zone': 1, 'image': 1 }, 'a board paste' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_editor_paste' ) )
