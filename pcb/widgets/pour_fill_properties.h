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
#ifndef POUR_FILL_PROPERTIES_H
#define POUR_FILL_PROPERTIES_H

#include <functional>
#include <optional>
#include <vector>

#include <wx/string.h>

#include <math/vector2d.h>
#include <widgets/document_properties.h>

class ZONE_SETTINGS;

/**
 * The fill rows of the Properties panel while placing a polygon pour is paused (Tab, #298), as Altium's: the Fill
 * Style, then the style's own fields (Solid: Remove Islands Less Than, Arc Approximation, Remove Necks Less Than;
 * Hatched: Track Width, Grid Size, Surround Pad With, Hatch Mode, Min Prim Length; None: Track Width, Surround Pad
 * With, Min Prim Length), then Pour Over and Remove Dead Copper for every style; Altium's Optimal Void Rotation is not
 * offered (#704). The rows edit a working copy of the pour's settings; the rows of the other styles are hidden, and
 * show as the style changes.
 */
struct POUR_FILL_STORES
{
    ZONE_SETTINGS*                       draft = nullptr; ///< the fill being chosen
    std::function<void()>                changed;         ///< after any row changed the draft
    std::function<wxString( long long )> formatLength;    ///< a length in board units, in the user's units
    std::function<wxString( long long )> formatArea;      ///< an area in board units, in the user's units
    std::function<std::optional<long long>( const wxString& )> parseArea;        ///< nothing for a text that is no area
    std::function<wxString()>                                  arcApproximation; ///< the board's, which every pour uses
};

/// The rows' keys, which the tests and the UI cases name.
namespace POUR_FILL_KEYS
{
inline const wxString FILL_STYLE = wxS( "pourFillStyle" );
inline const wxString REMOVE_ISLANDS = wxS( "pourRemoveIslands" );
inline const wxString ISLAND_AREA = wxS( "pourIslandArea" );
inline const wxString ARC_APPROXIMATION = wxS( "pourArcApproximation" );
inline const wxString REMOVE_NECKS = wxS( "pourRemoveNecks" );
inline const wxString NECK_WIDTH = wxS( "pourNeckWidth" );
inline const wxString HATCH_WIDTH = wxS( "pourHatchWidth" );
inline const wxString OUTLINE_WIDTH = wxS( "pourOutlineWidth" );
inline const wxString HATCH_GRID = wxS( "pourHatchGrid" );
inline const wxString PAD_SURROUND = wxS( "pourPadSurround" );
inline const wxString HATCH_MODE = wxS( "pourHatchMode" );
inline const wxString MIN_PRIMITIVE = wxS( "pourMinPrimitive" );
inline const wxString POUR_OVER = wxS( "pourOver" );
inline const wxString DEAD_COPPER = wxS( "pourDeadCopper" );
inline const wxString OUTLINE_VERTICES = wxS( "pourOutlineVertices" ); ///< the table, not a row
} // namespace POUR_FILL_KEYS

/// The fill rows, in the group \a aGroup.
DOCUMENT_PROPERTIES BuildPourFillProperties( const wxString& aGroup, const POUR_FILL_STORES& aStores );

/// How the Outline Vertices table writes a corner: X and Y in the user's units from the user's origin, and an angle.
struct POUR_OUTLINE_FORMATS
{
    std::function<wxString( int )>    x;     ///< an X coordinate in board units
    std::function<wxString( int )>    y;     ///< a Y coordinate in board units
    std::function<wxString( double )> angle; ///< an angle in degrees
};

/// The Outline Vertices table's rows for \a aCorners: Index (from 1), X, Y and Arc Angle, as Altium's.
std::vector<std::vector<wxString>> PourOutlineVertexRows( const std::vector<VECTOR2I>& aCorners,
                                                          const POUR_OUTLINE_FORMATS&  aFormats );

/// The Outline Vertices table, shown below a paused pour's rows; its rows are read from \a aCorners each refresh.
DOCUMENT_TABLE BuildPourOutlineTable( std::function<std::vector<VECTOR2I>()> aCorners, POUR_OUTLINE_FORMATS aFormats );

#endif // POUR_FILL_PROPERTIES_H
