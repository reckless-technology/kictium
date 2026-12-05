/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PCB_LIBRARY_MODEL_H
#define PCB_LIBRARY_MODEL_H

#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

#include <kiid.h>
#include <layer_ids.h>

class BOARD_ITEM;
class FOOTPRINT;

/**
 * What the PCB Library panel of the footprint editor lists (Altium-style note, 5.11): the footprints of a library with
 * their pad and primitive counts, and the primitives of one footprint. The panel asks these and keeps nothing of the
 * answers, so the lists are built and tested with no window.
 */

/// One row of the Footprints list.
struct PCB_LIBRARY_FOOTPRINT_ROW
{
    wxString m_name;
    int      m_padCount = 0;
    int      m_primitiveCount = 0; ///< every pad, graphic, text, rule area and 3D body; the fields are not primitives
};

/// One row of the Footprint Primitives list.
struct PCB_LIBRARY_PRIMITIVE_ROW
{
    wxString m_type;      ///< Track, Arc, Rectangle, Region, Pad, String, ...
    wxString m_name;      ///< a pad's number, a string's text, a rule area's name; empty for the rest
    int      m_xSize = 0; ///< internal units
    int      m_ySize = 0; ///< internal units
    wxString m_layer;     ///< the layer's canonical name, or MultiLayer for a pad on both outer copper layers
    KIID     m_uuid;      ///< the item, to select it on the canvas
};

/// The pads of \a aFootprint.
int PcbLibraryPadCount( const FOOTPRINT& aFootprint );

/// All the primitives of \a aFootprint, in the order the list shows them: pads, then the drawing items, the rule
/// areas and the 3D bodies. The mandatory fields (reference, value) are properties of the footprint, not primitives.
int PcbLibraryPrimitiveCount( const FOOTPRINT& aFootprint );

/// The Footprints list's row for \a aFootprint.
PCB_LIBRARY_FOOTPRINT_ROW PcbLibraryFootprintRow( const FOOTPRINT& aFootprint );

/// The Footprint Primitives list for \a aFootprint, one row per primitive, in the order the count counts them.
std::vector<PCB_LIBRARY_PRIMITIVE_ROW> PcbLibraryPrimitiveRows( const FOOTPRINT& aFootprint );

/// Altium's names for the kinds of primitive, for one item (an empty string for an item that is not a primitive).
wxString PcbLibraryPrimitiveType( const BOARD_ITEM& aItem );

/**
 * Whether \a aName matches \a aMask, the Mask box's text: case-insensitive, `*` for any run of characters and `?` for
 * one, and a mask with neither matches anywhere in the name. An empty mask matches everything.
 */
bool PcbLibraryMaskMatches( const wxString& aMask, const wxString& aName );

/// The indexes of \a aNames that \a aMask matches, in order.
std::vector<int> PcbLibraryMaskedIndexes( const wxString& aMask, const std::vector<wxString>& aNames );

/// The names of the Footprints list's columns and of the Footprint Primitives list's, in order.
std::vector<wxString> PcbLibraryFootprintColumns();
std::vector<wxString> PcbLibraryPrimitiveColumns();

#endif // PCB_LIBRARY_MODEL_H
