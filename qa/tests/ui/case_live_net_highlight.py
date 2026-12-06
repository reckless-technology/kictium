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
"""
Live net highlighting (#222), on the board of the net color case: two nets of top-layer tracks.

Scenario "shift" (the default): hovering a SIG track does nothing until Shift is held. With Shift down the other net
dims to about 60 % of the copper's luminance and SIG gets a pale outline that stands well above the dimmed board and
the canvas by luminance (the casing under it, black for a pale outline, is what carries it on a light board; the unit
tests cover that for every color). Letting Shift go ramps it away: the board is back exactly as it began, and that took
longer than a snap (at least half a second) and no longer than the ramp's 850 ms plus a margin.

Scenario "always": with "only when Shift is down" off, hovering alone highlights.
Scenario "off": with live highlighting off, Shift and hovering change nothing.

Only the start and end states and the time between them are asserted, not a picture part way through the ramp.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Points on the zoomed-to-fit test board in the 1600x1000 window, as in case_net_color_override.py
SIG_TRACK = ( 350, 386 )
OTHER_TRACK = ( 350, 621 )
BOARD_REGION = ( 35, 105, 985, 800 )

# A strip of pixels across the top edge of the SIG track, where its outline is drawn
EDGE_X = 600
EDGE_TOP = 352
EDGE_HEIGHT = 23

# The ramp out takes 850 ms; a loaded machine and the screenshot that observes it add to what is seen
RAMP_OUT_SECONDS = 0.85
RAMP_MARGIN_SECONDS = 2.5
MINIMUM_RAMP_SECONDS = 0.5


def luminance( color ):
    """The Rec. 709 luma of an ( red, green, blue ), 0 to 255. Judged by luminance, never by hue."""
    red, green, blue = color
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def column_luminances( session, x, top, height ):
    """The luminance of each pixel of a vertical strip of the screen, top to bottom."""
    text = session._run( [ 'import', '-window', 'root', '-crop', '1x%d+%d+%d' % ( height, x, top ), '+repage',
                           '-depth', '8', 'txt:-' ] ).stdout.decode()
    colors = [ tuple( int( value ) for value in match.groups() )
               for match in re.finditer( r'\( *(\d+), *(\d+), *(\d+)', text ) ]
    return [ luminance( color ) for color in colors ]


def wait_until_copper( session, copper, description ):
    """Wait for the other net's track to be exactly the copper color again, and return the seconds it took."""
    started = time.monotonic()
    harness.wait_for( lambda: session.pixel( *OTHER_TRACK ) == copper, 30, description, interval = 0.05 )
    return time.monotonic() - started


def arguments_for( parser ):
    parser.add_argument( '--scenario', default = 'shift', choices = [ 'shift', 'always', 'off' ] )


def case( session, arguments ):
    extra = { 'aui': { 'live_highlight_on': arguments.scenario != 'off',
                       'live_highlight_shift_only': arguments.scenario != 'always' } }

    session.start_editor( 'pcbnew', project_file = 'net_color_override.kicad_pcb', extra_editor = extra )

    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    copper = session.pixel( *OTHER_TRACK )
    session.check_picture( 'start', BOARD_REGION )

    if arguments.scenario == 'always':
        # Hovering alone highlights
        session.move( *SIG_TRACK )
        harness.wait_for( lambda: luminance( session.pixel( *OTHER_TRACK ) ) < luminance( copper ) - 10, 30,
                          'hovering alone to dim the other net', interval = 0.2 )
        session.wait_idle()
        dimmed = session.pixel( *OTHER_TRACK )
        session.check( 0.45 < luminance( dimmed ) / luminance( copper ) < 0.75,
                       'the dim is not about 60 %%: %s against %s' % ( dimmed, copper ) )

        session.move( *session.position( 'pcbnew', 'canvas_center' ) )
        wait_until_copper( session, copper, 'moving off the net to ramp the highlight away' )
        session.wait_idle()
        session.check_picture( 'start', BOARD_REGION )
        return

    # Hovering a net with no Shift held does nothing
    session.move( *SIG_TRACK )
    session.wait_idle()
    session.check( session.pixel( *OTHER_TRACK ) == copper, 'hovering without Shift dimmed the other net' )

    if arguments.scenario == 'off':
        session._run( [ 'xdotool', 'keydown', 'shift' ] )

        try:
            time.sleep( 2.0 )
            session.wait_idle()
            session.check( session.pixel( *OTHER_TRACK ) == copper, 'live highlighting dimmed while it is off' )
        finally:
            session._run( [ 'xdotool', 'keyup', 'shift' ] )

        session.move( *session.position( 'pcbnew', 'canvas_center' ) )
        session.wait_idle()
        session.check_picture( 'start', BOARD_REGION )
        return

    session._run( [ 'xdotool', 'keydown', 'shift' ] )

    try:
        harness.wait_for( lambda: luminance( session.pixel( *OTHER_TRACK ) ) < luminance( copper ) - 10, 30,
                          'Shift over a net to dim the other net', interval = 0.2 )

        # The end state of the ramp in: settled, and the same on every capture
        session.wait_idle()
        dimmed = session.pixel( *OTHER_TRACK )
        ratio = luminance( dimmed ) / luminance( copper )
        session.check( 0.45 < ratio < 0.75, 'the dim is not about 60 %%: %s against %s' % ( dimmed, copper ) )

        # The outline: a strip across the top edge of the SIG track, away from the cursor's cross hair, whose brightest
        # pixel is the pale outline. It stands well above the dimmed copper and the canvas by luminance, which is how
        # Jonny, who is colour blind, tells them apart, and it has a dark casing beside it.
        strip = column_luminances( session, EDGE_X, EDGE_TOP, EDGE_HEIGHT )
        background = column_luminances( session, EDGE_X, EDGE_TOP - 40, 1 )[0]
        outline = max( strip )
        session.check( outline >= 200, 'no pale outline across the edge of the SIG track: strip %s' % strip )
        session.check( outline - max( luminance( dimmed ), background ) >= 100,
                       'the outline (%.0f) does not stand above the dimmed copper (%.0f) and canvas (%.0f)'
                       % ( outline, luminance( dimmed ), background ) )
        session.check( min( strip ) <= 20, 'no dark casing beside the outline: strip %s' % strip )
        session.check_picture( 'highlighted', BOARD_REGION )
    finally:
        released = time.monotonic()
        session._run( [ 'xdotool', 'keyup', 'shift' ] )

    # Letting Shift go ramps it away, over about 850 ms: later than a snap, and within the duration and a margin
    wait_until_copper( session, copper, 'Shift up to ramp the highlight out' )
    total = time.monotonic() - released
    print( 'the ramp out took %.2f s to be seen finished' % total )
    session.check( total >= MINIMUM_RAMP_SECONDS, 'the highlight snapped away in %.2f s: it should ramp' % total )
    session.check( total <= RAMP_OUT_SECONDS + RAMP_MARGIN_SECONDS,
                   'the ramp out took %.2f s, over %.2f s plus a margin' % ( total, RAMP_OUT_SECONDS ) )

    # And the board is as it began, with the pointer where it began
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.check_picture( 'start', BOARD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'live_net_highlight', extra_arguments = arguments_for,
                                demo = 'net_color_override' ) )
