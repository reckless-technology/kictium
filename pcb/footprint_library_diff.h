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
#ifndef FOOTPRINT_LIBRARY_DIFF_H
#define FOOTPRINT_LIBRARY_DIFF_H

#include <vector>

#include <wx/string.h>

#include <layer_ids.h>
#include <lset.h>
#include <math/box2.h>

class FOOTPRINT;
class UNITS_PROVIDER;

/// Which copy of a footprint a differing primitive belongs to.
enum class FOOTPRINT_DIFF_SIDE
{
    BOARD,  ///< the footprint on the board (Altium's "PCB:")
    LIBRARY ///< the footprint in its library ("Library:")
};

/**
 * A primitive of one copy that has no equal in the other: a pad, a graphic or a rule area. A moved primitive is two
 * of these, one for each copy, as Altium's Update From PCB Libraries lists it.
 */
struct FOOTPRINT_DIFF_PRIMITIVE
{
    FOOTPRINT_DIFF_SIDE m_side;
    wxString            m_objectType;  ///< Pad, Track, Line, Arc, Circle, Rectangle, Region, Bezier, Rule Area
    wxString            m_identifier;  ///< a pad's number; empty for the others
    wxString            m_detail;      ///< "PCB: ..." or "Library: ...", the primitive and its layers
    LSET                m_layers;      ///< the layers it is on
    bool                m_hasHole;     ///< a drilled pad, counted under Pad Holes
    BOX2I               m_boundingBox; ///< where it is on the board, the library copy placed as the board's
};

/// The layers a comparison includes (Altium's Layers To Include), with its two hole rows.
struct FOOTPRINT_DIFF_LAYERS
{
    LSET m_layers = LSET::AllLayersMask();
    bool m_isPadHolesIncluded = true;
    bool m_isViaHolesIncluded = true; ///< a footprint holds no vias, so nothing is counted here; kept for the dialog
};

/// What differs between a board footprint and its library footprint.
struct FOOTPRINT_LIBRARY_DIFF
{
    std::vector<FOOTPRINT_DIFF_PRIMITIVE> m_primitives;

    bool IsMatch() const { return m_primitives.empty(); }

    /// The differing primitives on a layer (Altium's count on its layer tab).
    int CountOnLayer( PCB_LAYER_ID aLayer ) const;

    /// The differing drilled pads (the Pad Holes tab).
    int CountPadHoles() const;

    /// The layers with a differing primitive, in the board's layer order.
    std::vector<PCB_LAYER_ID> LayersWithDifferences() const;
};

/**
 * Compare a board footprint with the library footprint it came from, primitive by primitive: pads, graphics and rule
 * areas. The library copy is placed, turned and flipped as the board's, so both are compared and reported on the board;
 * the comparisons are the library parity check's (library_parity_compare.h). Texts are not compared: a designator or a
 * comment moved on the board is the board's own, as in Altium. Only primitives on an included layer are reported.
 *
 * @param aBoardFootprint is read, not changed; it is not const because the comparison copies it within its board.
 */
FOOTPRINT_LIBRARY_DIFF DiffFootprintWithLibrary( FOOTPRINT& aBoardFootprint, const FOOTPRINT& aLibraryFootprint,
                                                 const FOOTPRINT_DIFF_LAYERS& aLayers, UNITS_PROVIDER& aUnits );

#endif // FOOTPRINT_LIBRARY_DIFF_H
