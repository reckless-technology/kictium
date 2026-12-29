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
The project manager opens a project whose top-level sheets are none of them named after it, one of them missing
(#1156): the editor must load the sheets the project lists, not offer to create one named after the project.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    session.launch_in_manager( 'sch' )
    session.capture( 'opened' )
    title = session.window_title()
    session.check( 'page1' in title, 'the editor did not open the first listed sheet: %r' % title )
    session.check( not os.path.exists( os.path.join( session.project_directory, 'pic_programmer.kicad_sch' ) ),
                   'a sheet named after the project was made' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sch_top_level', demo = 'sch_top_level' ) )
