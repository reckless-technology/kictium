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
A clearance violation of the demo board written into its project as an exclusion, for the cases that open the project
with one.
"""

import json
import os

# The two objects of the exclusion: the track that runs down beside R14, and pad 1 of R14
OBJECT_IDS = [ '9da27a3c-3a0f-4e9b-be25-4698c7b3039d', 'd39fad1c-34ae-4e8c-bf85-59d1cd790931' ]

# What the editor shows by default, and the excluded markers, so that one can be clicked
VISIBLE_ITEMS = [ 'vias', 'footprint_text', 'footprint_anchors', 'ratsnest', 'grid', 'footprints_front',
                  'footprints_back', 'footprint_values', 'footprint_references', 'tracks', 'drc_errors',
                  'drawing_sheet', 'bitmaps', 'pads', 'zones', 'drc_warnings', 'drc_exclusions',
                  'locked_item_shadows', 'conflict_shadows', 'shapes' ]


def project_file( directory, extension ):
    return os.path.join( directory, 'pic_programmer.' + extension )


def add_exclusion( directory ):
    """Write the exclusion as the editor does: a position of 0, 0 is left empty."""
    with open( project_file( directory, 'kicad_pro' ), encoding = 'utf-8' ) as handle:
        project = json.load( handle )

    project['board']['design_settings']['drc_exclusions'] = [ {
        'marker': { 'error_type': 'DRCET_CLEARANCE', 'marker_type': 'MT_DRC', 'position': {},
                    'items': [ { 'value': item } for item in OBJECT_IDS ] } } ]

    with open( project_file( directory, 'kicad_pro' ), 'w', encoding = 'utf-8' ) as handle:
        json.dump( project, handle, indent = 2 )

    with open( project_file( directory, 'kicad_prl' ), 'w', encoding = 'utf-8' ) as handle:
        json.dump( { 'board': { 'visible_items': VISIBLE_ITEMS },
                     'meta': { 'filename': 'pic_programmer.kicad_prl', 'version': 7 } }, handle, indent = 2 )
