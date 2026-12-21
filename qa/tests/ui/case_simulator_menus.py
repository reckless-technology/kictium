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
sequence reached the simulator, a frame with no canvas, through the tree's mnemonics.

Last, R, the simulator's own key for Run Simulation, is pressed, and the plot must change. The Altium-style table binds
R to the Reports key sequence in every program, and the simulator has no Reports menu: if R runs nothing here, that is
a bug of its own, older than #901.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

SIMULATOR_TITLE = r'Simulator'

# Inside the simulator's window: the menu bar, the menu a click on a title opens under it, and the View title (File,
# View, Simulation, Preferences and Help; File and View are as wide as the Gerber viewer's, measured at 1600 x 1000)
MENU_BAR = ( 0, 0, 520, 28 )
MENU_REGION = ( 0, 0, 520, 560 )
VIEW_TITLE = ( 62, 14 )

# Below the menu bar and the toolbar: the plot, which a run fills
PLOT_TOP = 80

RUN_SECONDS = 60


def case( session, arguments ):
    session.launch( 'sch', project_file = 'rectifier.kicad_sch' )
    session.wait_idle()

    session.key( 't', 's' )
    simulator = session.wait_for_window( SIMULATOR_TITLE )
    session.wait_idle()

    x, y, width, height = session.window_geometry( simulator )

    def inside( region ):
        return ( x + region[0], y + region[1], region[2], region[3] )

    def view_title():
        return ( x + VIEW_TITLE[0], y + VIEW_TITLE[1] )

    session.check_picture( 'menu_bar', inside( MENU_BAR ) )

    session.click( *view_title() )
    session.wait_idle()
    session.check_picture( 'view_menu', inside( MENU_REGION ) )

    # A second click on the title closes the menu (Esc is sent to the window, not to the menu that has the grab)
    session.click( *view_title() )
    session.wait_idle()

    # A frame can drop the first key after a menu closes (#266), so the frame has the focus before a sequence starts
    session.raise_window( simulator )
    session.wait_idle()

    session.key( 'v', 'g', window = simulator )
    session.wait_idle()

    session.click( *view_title() )
    session.wait_idle()
    session.check_picture( 'view_menu_after_sequence', inside( MENU_REGION ) )

    session.click( *view_title() )
    session.wait_idle()
    session.raise_window( simulator )
    session.wait_idle()

    plot = ( x, y + PLOT_TOP, width, height - PLOT_TOP )
    baseline = os.path.join( session.work_dir, 'plot_before_run.png' )

    with open( baseline, 'wb' ) as handle:
        handle.write( session.grab( plot ) )

    session.key( 'r', window = simulator )

    try:
        session.wait_for_change( plot, baseline, timeout = RUN_SECONDS )
    except harness.CaseFailure as failure:
        raise harness.CaseFailure( 'R did not run the simulation: the plot did not change in %d s (%s). Not a #901 '
                                   'failure: R is likely taken from Run Simulation by common.Sequence.reports in '
                                   'default.hotkeys, a bug on main to fix apart, with its own check' % ( RUN_SECONDS,
                                                                                                        failure ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'simulator_menus', demo = os.path.join( 'simulation', 'rectifier' ) ) )
