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
Every column of a saved Net Inspector report names the unit its numbers are in (#1221): the board's unit for a length,
whichever it is, and picoseconds for a delay, also right after the time delay details are switched on.
"""

import csv
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

CONFIG_BUTTON = ( 1001, 724 )
SHOW_TIME_DOMAIN_ITEM = ( 1118, 651 )
SAVE_REPORT_ITEM = ( 1120, 679 )
SAVE_BUTTON = ( 1298, 888 )
EMPTY_CANVAS = ( 60, 655 )
SAVE_DIALOG_TITLE = r'^Save Net Inspector Report File$'

# millimeters in one of each length unit a header can name
MILLIMETERS = { 'mm': 1.0, 'mils': 0.0254, 'in': 25.4, 'µm': 0.001 }

# what the report's columns hold, before the two per layer
NOT_MEASURED = [ 'Net Name', 'Net Chain', 'Netclass', 'Via Count', 'Pad Count' ]
LENGTHS = [ 'Net Length', 'Net Chain Length', 'Via Length', 'Track Length', 'Die Length', 'Unrouted Length' ]
DELAYS = [ 'Net Delay', 'Net Chain Delay', 'Via Delay', 'Track Delay', 'Die Delay' ]


def choose( session, item ):
    session.click( *CONFIG_BUTTON )
    session.wait_idle()
    session.click( *item )
    session.wait_idle()


def save_report( session, name ):
    """Save the report as name.csv beside the project and return { column: ( unit, { net: text } ) }."""
    choose( session, SAVE_REPORT_ITEM )
    dialog = session.wait_for_window( SAVE_DIALOG_TITLE )
    session.wait_idle()
    session.key( *name, 'period', 'c', 's', 'v', window = dialog )
    session.wait_idle()
    session.click( *SAVE_BUTTON )
    path = os.path.join( session.project_directory, name + '.csv' )
    harness.wait_for( lambda: os.path.exists( path ) and os.path.getsize( path ) > 0, 20, 'the report ' + name )
    session.wait_idle()

    with open( path, encoding = 'utf-8' ) as handle:
        rows = list( csv.reader( handle, delimiter = ';' ) )

    columns = {}

    for index, header in enumerate( rows[0][:-1] ):
        column, _, unit = header.partition( ' (' )
        columns[column] = ( unit.rstrip( ')' ), { row[0]: row[index] for row in rows[1:] } )

    session.check( len( columns[rows[0][0]][1] ) > 10, 'the report %s lists hardly any net' % name )
    return columns


def switch_units( session ):
    # The key goes to the board, which the pointer has to be over
    session.click( *EMPTY_CANVAS )
    session.key( 'q' )
    session.wait_idle()


def check_units( session, report, length_unit, quantities, name ):
    layers = [ column for column in report if column not in NOT_MEASURED + LENGTHS + DELAYS ]
    session.check( len( layers ) >= 2, '%s has no column per layer: %s' % ( name, list( report ) ) )

    for column in NOT_MEASURED + quantities + layers:
        session.check( column in report, '%s has no column %r: %s' % ( name, column, list( report ) ) )

        if column in NOT_MEASURED:
            expected = ''
        elif column in DELAYS or ( column in layers and quantities[0] in DELAYS ):
            expected = 'ps'
        else:
            expected = length_unit

        session.check( report[column][0] == expected,
                       '%s labels %r with %r, not %r' % ( name, column, report[column][0], expected ) )


def check_same_lengths( session, report, reference, name ):
    """Each length, taken in the unit its header names, is the one the millimeter report gives."""
    for column, ( unit, values ) in reference.items():
        if unit != 'mm':
            continue

        other_unit, other_values = report[column]

        for net, text in values.items():
            if text:
                difference = float( other_values[net] ) * MILLIMETERS[other_unit] - float( text )
                session.check( abs( difference ) < 0.002,
                               '%s: %r of %s is %s %s, not %s mm' % ( name, column, net, other_values[net],
                                                                      other_unit, text ) )


def case( session, arguments ):
    session.launch( 'pcb', extra_editor = { 'system': { 'units': 1 }, 'aui': { 'show_net_inspector': True } } )

    millimeters = save_report( session, 'millimeters' )
    check_units( session, millimeters, 'mm', LENGTHS, 'the millimeter report' )

    # Switch to the imperial unit last used, mils
    switch_units( session )
    mils = save_report( session, 'mils' )
    check_units( session, mils, 'mils', LENGTHS, 'the mils report' )
    check_same_lengths( session, mils, millimeters, 'the mils report' )

    switch_units( session )
    choose( session, SHOW_TIME_DOMAIN_ITEM )
    delays = save_report( session, 'delays' )
    check_units( session, delays, 'mm', DELAYS + [ 'Unrouted Length' ], 'the time delay report' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'net_inspector_report' ) )
