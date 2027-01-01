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
(#1218). Three clipboards are pasted into the demo library's RV2X4, each followed by a save, and the file is read back:

- a footprint turned by 90 degrees, as the PCB editor copies it: a line and a zone, which arrive in the footprint's own
  frame, and a 3D model, which is named as left out (#1286);
- a footprint's contents, as the footprint editor itself copies them: a line and a point;
- a board's contents, as the PCB editor copies them: a line, a point, a zone and an image, which a footprint can hold,
  and a track and a via, which it cannot. The editor says that those two were left out.
"""

import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor
from ui_common.held_input import send

CANVAS_POINT = ( 800, 520 )

# The tool's name in the status bar
TOOL_NAME = ( 1210, 978, 80, 22 )

# The right end of the information bar, which opens over the top of the canvas: plain canvas while it is closed, clear
# of the heads-up display, whose numbers change with every move
INFO_BAR = ( 900, 100, 150, 28 )
CLOSE_INFO_BAR = ( 1066, 109 )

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

# A footprint turned by 90 degrees as the board holds it: its children are in the footprint's own frame, where the line
# runs 7 mm along x from the zone's first corner and the zone's long side lies along it. Its 3D model is not taken over
ROTATED_CLIP = '''(kicad_pcb (version 20261031) (generator "pcbnew") (generator_version "10.99")
  (layers (0 "F.Cu" signal) (2 "B.Cu" signal) (5 "F.SilkS" user "F.Silkscreen") (25 "Edge.Cuts" user))
  (footprint "library:turned" (layer "F.Cu") (at 5 5 90)
    (fp_line (start 0 0) (end 7 0) (stroke (width 0.2) (type solid)) (layer "F.SilkS")
      (uuid "88888888-8888-4888-8888-888888888881"))
    (zone (net 0) (net_name "") (layer "F.Cu") (uuid "88888888-8888-4888-8888-888888888882") (hatch edge 0.5)
      (connect_pads (clearance 0.5)) (min_thickness 0.25) (filled_areas_thickness no)
      (fill (thermal_gap 0.5) (thermal_bridge_width 0.5))
      (polygon (pts (xy 0 0) (xy 7 0) (xy 7 1) (xy 0 1))))
    (model "turned.step" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0))))
)'''

KINDS = ( 'fp_line', 'point', 'zone', 'image' )


def offsets( points ):
    '''Each point's distance from the first, in millimeters'''
    return [( round( x - points[0][0], 4 ), round( y - points[0][1], 4 ) ) for x, y in points]


def rotated_paste_shapes( text ):
    '''The 7 mm line and the zone of ROTATED_CLIP as the saved footprint holds them, each from its first point'''
    pair = r'\(%s\s+(-?[\d.]+)\s+(-?[\d.]+)\)'
    lines = []

    for block in re.findall( r'\(fp_line\s.*?\(stroke', text, re.S ):
        ends = [[float( v ) for v in re.search( pair % word, block ).groups()] for word in ( 'start', 'end' )]
        dx, dy = offsets( ends )[1]

        if abs( dx ** 2 + dy ** 2 - 49 ) < 0.01:
            lines.append( ( ends[0], ends[1] ) )

    zones = []

    for block in re.findall( r'\(zone\s.*?\(polygon\s+\(pts((?:\s*\(xy[^)]*\))*)', text, re.S ):
        corners = [( float( x ), float( y ) ) for x, y in re.findall( pair % 'xy', block )]

        if len( corners ) == 4 and any( abs( x ** 2 + y ** 2 - 49 ) < 0.01 for x, y in offsets( corners ) ):
            zones.append( corners )

    return lines, zones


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

    def is_said( before ):
        '''
        Whether the information bar has opened since `before`. It closes by itself, so this does not wait for an idle
        editor, which a loaded machine can be slow to give.
        '''
        time.sleep( 2 * harness.TIME_SCALE )
        after = os.path.join( session.output_dir, 'footprint_editor_paste.after_paste.actual.png' )

        with open( after, 'wb' ) as handle:
            handle.write( session.grab( INFO_BAR ) )

        return session.pictures_differ( before, after )

    def close_bar():
        session.click( *CLOSE_INFO_BAR )
        session.move( *CANVAS_POINT )
        session.wait_idle()

    def paste( clip ):
        '''Paste the clipboard and drop it, and give whether the information bar said anything of it'''
        set_clipboard( clip )
        session.move( *CANVAS_POINT )
        session.wait_idle()
        bar = session.capture( 'before_paste', INFO_BAR )
        tool = session.capture( 'before_move', TOOL_NAME )
        session.key( 'ctrl+v' )
        # What is pasted follows the pointer until a click: the editor is not idle meanwhile, and the status bar says
        # Move
        session.wait_for_change( TOOL_NAME, tool, 60 )
        send( session, 'click', '1' )
        # Said once what was pasted has been dropped
        said = is_said( bar )
        session.wait_idle()

        if said:
            close_bar()

        return said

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

    session.check( paste( ROTATED_CLIP ), 'nothing said that the 3D model was left out' )
    save()

    with open( path, 'r' ) as handle:
        text = handle.read()

    lines, zones = rotated_paste_shapes( text )
    session.check( len( lines ) == 1 and len( zones ) == 1,
                   'the turned footprint pasted as %d lines and %d zones' % ( len( lines ), len( zones ) ) )

    if lines and zones:
        # Both in one frame: the line from its start, the zone's corners from the same point
        corners = offsets( [lines[0][0]] + [lines[0][1]] + zones[0] )[1:]
        session.check( corners == [( 7, 0 ), ( 0, 0 ), ( 7, 0 ), ( 7, 1 ), ( 0, 1 )],
                       'the turned footprint\'s line and zone lie at %s' % corners )

    session.check( 'turned.step' not in text, 'the 3D model was taken over' )

    # A track alone: nothing to place, so nothing goes on the pointer, and the editor must still say so
    set_clipboard( TRACK_CLIP )
    bar = session.capture( 'before_track', INFO_BAR )
    session.key( 'ctrl+v' )
    session.check( is_said( bar ), 'nothing said that the only item, a track, was not pasted' )
    session.wait_idle()
    close_bar()

    before = counts()
    session.check( not paste( FOOTPRINT_CLIP ), 'something was said of a paste which left nothing out' )
    save()
    check_added( before, { 'fp_line': 1, 'point': 1, 'zone': 0, 'image': 0 }, 'a footprint paste' )

    before = counts()
    session.check( paste( BOARD_CLIP ), 'nothing said that the track and the via were left out' )
    save()
    check_added( before, { 'fp_line': 1, 'point': 1, 'zone': 1, 'image': 1 }, 'a board paste' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_editor_paste' ) )
