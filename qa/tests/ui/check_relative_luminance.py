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
The harness's relative_luminance linearizes a channel below 0.03928 (WCAG 2.0's figure). sRGB itself, and the copies
several cases kept until #856, put the break at 0.04045. No 8-bit channel lies between the two (10 / 255 is 0.0392 and
11 / 255 is 0.0431), so the two give the same luminance for every color a screen capture holds. This checks that for
each of the 256 channel values, bit for bit, and so for every color, the luminance being a fixed sum of the three.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def srgb_relative_luminance( color ):
    """The relative luminance with the sRGB break at 0.04045, as the cases computed it before #856."""
    def linear( channel ):
        value = channel / 255.0
        return value / 12.92 if value <= 0.04045 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = ( linear( channel ) for channel in color )
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def main():
    differing = []

    for value in range( 256 ):
        for color in ( ( value, 0, 0 ), ( 0, value, 0 ), ( 0, 0, value ), ( value, value, value ) ):
            if harness.relative_luminance( color ) != srgb_relative_luminance( color ):
                differing.append( color )

    for color in differing:
        print( 'the two breaks differ at %s: %r against %r'
               % ( color, harness.relative_luminance( color ), srgb_relative_luminance( color ) ) )

    print( '256 channel values compared on each channel and on gray, %d differ' % len( differing ) )
    return 1 if differing else 0


if __name__ == '__main__':
    sys.exit( main() )
