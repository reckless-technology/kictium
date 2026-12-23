/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#ifndef ALTIUM_STROKE_ADVANCES_H
#define ALTIUM_STROKE_ADVANCES_H

#include "altium_parser_pcb.h"

#include <map>

#include <wx/string.h>

/**
 * Glyph advances of Altium's stroke fonts, in units of the text height, fitted by least squares
 * to the stored text boxes of 58 boards (ink width = box width - stroke width; 427 sans-serif,
 * 201 default and 1,357 serif strings, median error 1.0 %, 0.2 % and 1.3 %), and checked against
 * Altium's own Gerbers.  A character not in a table takes the table's fallback advance.
 *
 * The serif table holds fitted advances only for glyphs that occur at least 45 times in those
 * strings (digits, most capitals, space, e, k and m); the rest, which the strings cannot tell apart
 * (a lower case letter occurs in a few words, always with the same neighbors), take an advance
 * scaled from KiCad's own stroke glyph width: 0.743 times it plus 0.209 text heights, the line
 * through the well-determined glyphs.
 */
struct ALTIUM_STROKE_ADVANCES
{
    std::map<wxUniChar, double> advance;
    double                      gap; ///< taken off a run's sum: the last advance's trailing space
    double                      fallback;
    std::map<wxUniChar, double> lastGlyph; ///< added when the character ends the run
};


inline const ALTIUM_STROKE_ADVANCES& AltiumStrokeAdvances( ATEXT6::STROKE_FONT_TYPE aFont )
{
    static const ALTIUM_STROKE_ADVANCES sansserif{
        { { ' ', 0.786 }, { '+', 0.915 }, { '-', 0.901 }, { '.', 0.257 }, { '/', 0.711 }, { '0', 0.906 },
          { '1', 0.679 }, { '2', 0.909 }, { '3', 0.93 },  { '4', 0.976 }, { '5', 0.901 }, { '6', 0.897 },
          { '7', 0.946 }, { '8', 0.944 }, { '9', 0.9 },   { 'A', 0.957 }, { 'B', 0.95 },  { 'C', 1.009 },
          { 'D', 0.9 },   { 'E', 0.762 }, { 'F', 0.74 },  { 'G', 0.899 }, { 'H', 0.972 }, { 'I', 0.188 },
          { 'K', 0.844 }, { 'L', 0.706 }, { 'M', 1.096 }, { 'N', 0.984 }, { 'O', 0.991 }, { 'P', 0.886 },
          { 'R', 0.897 }, { 'S', 0.88 },  { 'T', 0.809 }, { 'U', 0.985 }, { 'V', 0.889 }, { 'W', 1.159 },
          { 'X', 0.901 }, { 'Y', 0.96 },  { '_', 0.899 }, { 'k', 0.668 }, { 'n', 0.795 }, { 'u', 0.831 } },
        0.107,
        0.9,
        { { '+', 0.248 }, { '1', -0.179 }, { 'S', 0.092 }, { 'T', 0.166 }, { 'W', 0.078 } }
    };

    static const ALTIUM_STROKE_ADVANCES default_{
        { { ' ', 1.024 }, { '(', 0.811 }, { ')', 0.811 }, { '+', 0.957 }, { '-', 0.956 }, { '.', 0.778 },
          { '/', 1.018 }, { '0', 0.997 }, { '1', 0.821 }, { '2', 0.994 }, { '3', 1.003 }, { '4', 1.004 },
          { '5', 0.987 }, { '6', 1.001 }, { '7', 1.002 }, { '8', 0.997 }, { '9', 1.007 }, { 'A', 1.011 },
          { 'B', 1.004 }, { 'C', 0.992 }, { 'D', 1.009 }, { 'E', 1.0 },   { 'F', 0.996 }, { 'G', 0.96 },
          { 'H', 1.033 }, { 'I', 0.844 }, { 'J', 1.026 }, { 'K', 0.998 }, { 'L', 0.996 }, { 'M', 1.005 },
          { 'N', 0.993 }, { 'O', 1.04 },  { 'P', 0.998 }, { 'R', 0.99 },  { 'S', 0.996 }, { 'T', 1.013 },
          { 'U', 1.032 }, { 'V', 0.986 }, { 'W', 1.06 },  { 'X', 0.944 }, { '_', 0.961 }, { 'a', 1.003 },
          { 'b', 0.991 }, { 'c', 1.08 },  { 'd', 1.035 }, { 'e', 1.046 }, { 'h', 0.944 }, { 'i', 0.844 },
          { 'k', 0.901 }, { 'l', 0.785 }, { 'm', 1.007 }, { 'n', 1.009 }, { 'o', 0.903 }, { 'p', 1.005 },
          { 'r', 0.942 }, { 's', 1.048 }, { 't', 0.825 }, { 'u', 1.015 }, { 'x', 0.787 }, { 'y', 1.042 },
          { 'z', 1.046 } },
        0.172,
        0.998,
        {}
    };

    static const ALTIUM_STROKE_ADVANCES serif{
        { { ' ', 0.69 },  { '&', 1.129 }, { '\'', 0.563 }, { '(', 0.704 }, { ')', 0.704 }, { '+', 1.129 },
          { ',', 0.563 }, { '-', 1.129 }, { '.', 0.563 },  { '/', 0.987 }, { '0', 0.874 }, { '1', 0.611 },
          { '2', 0.837 }, { '3', 0.839 }, { '4', 0.919 },  { '5', 0.851 }, { '6', 0.816 }, { '7', 0.824 },
          { '8', 0.841 }, { '9', 0.827 }, { 'A', 0.958 },  { 'B', 0.934 }, { 'C', 0.884 }, { 'D', 1.005 },
          { 'E', 0.931 }, { 'F', 0.846 }, { 'G', 0.952 },  { 'H', 1.164 }, { 'I', 0.618 }, { 'J', 0.775 },
          { 'K', 0.992 }, { 'L', 0.958 }, { 'M', 1.181 },  { 'N', 1.027 }, { 'O', 0.979 }, { 'P', 1.087 },
          { 'Q', 0.987 }, { 'R', 1.037 }, { 'S', 0.872 },  { 'T', 0.752 }, { 'U', 0.987 }, { 'V', 0.994 },
          { 'W', 1.058 }, { 'X', 0.917 }, { 'Y', 0.846 },  { '_', 0.775 }, { 'a', 0.881 }, { 'b', 0.881 },
          { 'c', 0.846 }, { 'd', 0.881 }, { 'e', 0.872 },  { 'f', 0.634 }, { 'g', 0.881 }, { 'h', 0.881 },
          { 'i', 0.563 }, { 'k', 0.935 }, { 'l', 0.598 },  { 'm', 1.37 },  { 'n', 0.881 }, { 'o', 0.881 },
          { 'p', 0.881 }, { 'q', 0.881 }, { 'r', 0.669 },  { 's', 0.81 },  { 't', 0.634 }, { 'u', 0.881 },
          { 'v', 0.775 }, { 'w', 0.987 }, { 'x', 0.81 },   { 'y', 0.775 }, { 'z', 0.81 } },
        0.071,
        0.9,
        {}
    };

    switch( aFont )
    {
    case ATEXT6::STROKE_FONT_TYPE::DEFAULT: return default_;
    case ATEXT6::STROKE_FONT_TYPE::SERIF: return serif;
    default: return sansserif;
    }
}


/**
 * The width of a run of text in Altium's stroke font \a aFont, in units of the text height: the ink from the first
 * glyph to the last, without the stroke width (Altium's box of the run is this times the height, plus the stroke).
 */
inline double AltiumStrokeRunWidth( const wxString& aRun, ATEXT6::STROKE_FONT_TYPE aFont )
{
    if( aRun.IsEmpty() )
        return 0.0;

    const ALTIUM_STROKE_ADVANCES& font = AltiumStrokeAdvances( aFont );
    double                        sum = -font.gap;

    for( wxUniChar c : aRun )
    {
        auto it = font.advance.find( c );
        sum += it != font.advance.end() ? it->second : font.fallback;
    }

    if( auto it = font.lastGlyph.find( aRun.Last() ); it != font.lastGlyph.end() )
        sum += it->second;

    return sum;
}

#endif // ALTIUM_STROKE_ADVANCES_H
