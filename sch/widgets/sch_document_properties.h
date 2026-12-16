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

#ifndef SCH_DOCUMENT_PROPERTIES_H
#define SCH_DOCUMENT_PROPERTIES_H

#include <functional>

#include <gal/gal_display_options.h>
#include <widgets/document_properties.h>
#include <units_provider.h>

class PAGE_INFO;
struct SNAP_INFERENCE_SETTINGS;
struct SCH_SELECTION_FILTER_OPTIONS;

/**
 * The real settings the sheet's document properties read and write, plus the few things only the editor frame can do.
 *
 * As for the board (PCB_DOCUMENT_STORES), the pointers are the live stores and the functions the frame's own paths.
 */
struct SCH_DOCUMENT_STORES
{
    std::function<const PAGE_INFO&()> getPage; ///< The current sheet's page, fetched when read
    SCH_SELECTION_FILTER_OPTIONS*     filter = nullptr;
    SNAP_INFERENCE_SETTINGS*          inference = nullptr;
    KIGFX::GRID_SNAPPING*             gridSnapping = nullptr;

    std::function<EDA_UNITS()>           getUnits;
    std::function<void( EDA_UNITS )>     setUnits;
    std::function<wxArrayString()>       gridNames;
    std::function<int()>                 getGridIndex;
    std::function<void( int )>           selectGrid;
    std::function<bool()>                getGridVisible;
    std::function<void( bool )>          setGridVisible;
    std::function<void()>                filterChanged;
    std::function<wxString( long long )> formatLength; ///< A length in internal units, in the user's units

    /**
     * True for the symbol editor's Library Options (#303): the Selection Filter rows are the kinds a symbol holds, in the
     * order the symbol editor's Selection Filter pane shows them (All items, Locked items, Pins, Text, Graphics, Other
     * items), not the schematic's.
     */
    bool isSymbolLibrary = false;

    /// The symbol editor's View options, for its Library Options (#303); the schematic editor leaves them empty
    std::function<bool()>       getShowHiddenPins;
    std::function<void( bool )> setShowHiddenPins;
    std::function<bool()>       getShowHiddenFields;
    std::function<void( bool )> setShowHiddenFields;
};

/// The row keys, which the tests and the UI cases name.
namespace SCH_DOCUMENT_KEYS
{
inline const wxString FILTER_ALL = wxS( "filter.all" );
inline const wxString FILTER_LOCKED = wxS( "filter.locked" );
inline const wxString FILTER_SYMBOLS = wxS( "filter.symbols" );
inline const wxString FILTER_TEXT = wxS( "filter.text" );
inline const wxString FILTER_WIRES = wxS( "filter.wires" );
inline const wxString FILTER_LABELS = wxS( "filter.labels" );
inline const wxString FILTER_PINS = wxS( "filter.pins" );
inline const wxString FILTER_GRAPHICS = wxS( "filter.graphics" );
inline const wxString FILTER_IMAGES = wxS( "filter.images" );
inline const wxString FILTER_RULE_AREAS = wxS( "filter.ruleAreas" );
inline const wxString FILTER_OTHER = wxS( "filter.other" );
inline const wxString UNITS = wxS( "general.units" );
inline const wxString GRID_CURRENT = wxS( "general.grid" );
inline const wxString GRID_VISIBLE = wxS( "general.gridVisible" );
inline const wxString SNAP_GRID = wxS( "general.snapGrid" );
inline const wxString SNAP_OBJECT_GEOMETRY = wxS( "general.snapObjectGeometry" );
inline const wxString SNAP_CONSTRUCTION = wxS( "general.snapConstruction" );
inline const wxString SNAP_TANGENT_NORMAL = wxS( "general.snapTangentNormal" );
inline const wxString SNAP_ALIGNMENT = wxS( "general.snapAlignment" );
inline const wxString SHOW_HIDDEN_PINS = wxS( "general.showHiddenPins" );
inline const wxString SHOW_HIDDEN_FIELDS = wxS( "general.showHiddenFields" );
inline const wxString PAGE_SIZE = wxS( "page.size" );
inline const wxString PAGE_WIDTH = wxS( "page.width" );
inline const wxString PAGE_HEIGHT = wxS( "page.height" );
inline const wxString PAGE_ORIENTATION = wxS( "page.orientation" );
} // namespace SCH_DOCUMENT_KEYS

/**
 * The properties of the sheet itself, which the Properties panel shows when nothing is selected: the Selection
 * Filter, the general settings (units, grid, snapping) and the page.
 */
DOCUMENT_PROPERTIES BuildSchDocumentProperties( const SCH_DOCUMENT_STORES& aStores );

#endif // SCH_DOCUMENT_PROPERTIES_H
