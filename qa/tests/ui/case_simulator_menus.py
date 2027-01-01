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
The simulator's menu bar and keys (#901). The schematic editor opens the rectifier demo, and Tools > Simulator (T S)
opens the simulator, which loads the demo's workbook. Captured: the menu bar and the View menu, clicked open. V G (View,
Show Grid) is then typed as a key sequence and the View menu is opened again, where Show Grid has lost its check: the
sequence reached the simulator, a frame with no canvas, through the tree's mnemonics. Last, R runs the simulation and
the plot changes (#938): the simulator has no Reports root, so R reaches its own Run Simulation.

The simulator opens as a small window over the schematic editor, so it is sized and placed first, and every picture is
inside its rectangle.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

SIMULATOR_TITLE = r'Simulator'

# The simulator's window, sized and placed so that its menus have room and nothing of the editor under it is captured
SIMULATOR_SIZE = ( 1280, 800 )

# Inside the simulator's window: the menu bar, the menu a click on a title opens under it, and the View title (File,
# View, Simulation, Preferences and Help; File and View are as wide as the Gerber viewer's, measured at 1600 x 1000)
MENU_BAR = ( 0, 0, 520, 28 )
MENU_REGION = ( 0, 0, 520, 560 )
VIEW_TITLE = ( 62, 14 )

# Inside the simulator's window: the plot, empty until the workbook's analysis runs (#938)
PLOT_REGION = ( 40, 90, 760, 480 )

# A transient run of the rectifier takes a few seconds; the plot is unchanged after this long only if R did not run it
RUN_TIMEOUT = 60


def case( session, arguments ):
    session.launch( 'sch', project_file = 'rectifier.kicad_sch' )
    session.wait_idle()

    session.key( 't', 's' )
    simulator = session.wait_for_window( SIMULATOR_TITLE )

    session._run( [ 'xdotool', 'windowsize', '--sync', str( simulator ), str( SIMULATOR_SIZE[0] ),
                    str( SIMULATOR_SIZE[1] ) ] )
    session._run( [ 'xdotool', 'windowmove', '--sync', str( simulator ), '0', '0' ] )
    session.raise_window( simulator )
    session.wait_idle()

    x, y, width, height = session.window_geometry( simulator )
    session.check( ( x, y, width, height ) == ( 0, 0 ) + SIMULATOR_SIZE,
                   'the simulator window is at %r, not at 0, 0 and %d x %d' % ( ( x, y, width, height ),
                                                                              *SIMULATOR_SIZE ) )

    def inside( region ):
        # Every picture lies within the simulator's window
        session.check( region[0] + region[2] <= width and region[1] + region[3] <= height,
                       'the region %r runs past the simulator window' % ( region, ) )
        return ( x + region[0], y + region[1], region[2], region[3] )

    def view_title():
        return ( x + VIEW_TITLE[0], y + VIEW_TITLE[1] )

    session.check_picture( 'menu_bar', inside( MENU_BAR ) )

    known = session.open_menu( *view_title() )
    session.wait_idle()
    session.check_picture( 'view_menu', inside( MENU_REGION ) )

    # A second click on the title closes the menu (Esc is sent to the window, not to the menu that has the grab)
    session.click( *view_title() )
    session.wait_for_popup_gone( known )
    session.wait_idle()

    # A frame can drop the first key after a menu closes (#266), so the frame has the focus before a sequence starts
    session.raise_window( simulator )
    session.wait_idle()

    session.key( 'v', 'g', window = simulator )
    session.wait_idle()

    known = session.open_menu( *view_title() )
    session.wait_idle()
    session.check_picture( 'view_menu_after_sequence', inside( MENU_REGION ) )

    session.click( *view_title() )
    session.wait_for_popup_gone( known )
    session.wait_idle()

    # R runs the simulation (#938). The baseline is taken once the window is idle, so only the run can change the plot
    session.raise_window( simulator )
    session.wait_idle()
    plot = inside( PLOT_REGION )
    baseline = session.capture( 'plot_before_run', plot )

    session.key( 'r', window = simulator )
    session.wait_for_change( plot, baseline, timeout = RUN_TIMEOUT )
    session.wait_idle()
    session.check_picture( 'plot_after_run', plot )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'simulator_menus', demo = os.path.join( 'simulation', 'rectifier' ) ) )
