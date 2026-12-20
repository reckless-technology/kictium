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
Color measures the cases share, judged by luminance and never by hue. The WCAG relative luminance and
contrast ratio are the harness's (relative_luminance, contrast_ratio); this is the plain Rec. 709 luma.
"""


def luma( color ):
    """The Rec. 709 luma of an ( red, green, blue ), 0 to 255. Judged by luminance, never by hue."""
    red, green, blue = color
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def is_pale( color, copper ):
    """Whether a pixel is clearly lighter than the copper color (the net's own color, white, is)."""
    return luma( color ) > luma( copper ) + 40
