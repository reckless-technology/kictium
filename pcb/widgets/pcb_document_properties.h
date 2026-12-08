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

#ifndef PCB_DOCUMENT_PROPERTIES_H
#define PCB_DOCUMENT_PROPERTIES_H

#include <functional>

#include <gal/gal_display_options.h>
#include <widgets/document_properties.h>
#include <units_provider.h>

class BOARD;
struct MAGNETIC_SETTINGS;
struct SNAP_INFERENCE_SETTINGS;
struct PCB_SELECTION_FILTER_OPTIONS;

/**
 * The real settings the board's document properties read and write, plus the few things only the editor frame can do.
 *
 * The pointers are the live stores themselves (the selection tool's filter, the editor's magnetic and inference
 * settings, the canvas's grid snapping), never copies, so an edit of a row is an edit of the setting the Selection
 * Filter pane, the Preferences snapping page and the snap tools read.  The functions are the frame's own paths for
 * what has side effects (the grid action refreshes the canvas, a units change refreshes every dialog).
 */
struct PCB_DOCUMENT_STORES
{
    BOARD*                        board = nullptr;
    PCB_SELECTION_FILTER_OPTIONS* filter = nullptr;
    MAGNETIC_SETTINGS*            magnetic = nullptr;
    SNAP_INFERENCE_SETTINGS*      inference = nullptr;
    KIGFX::GRID_SNAPPING*         gridSnapping = nullptr;

    std::function<EDA_UNITS()>             getUnits;
    std::function<void( EDA_UNITS )>       setUnits;
    std::function<wxArrayString()>         gridNames; ///< The grid list, in the user's units
    std::function<int()>                   getGridIndex;
    std::function<void( int )>             selectGrid;
    std::function<bool()>                  getGridVisible;
    std::function<void( bool )>            setGridVisible;
    std::function<long long( bool )>       getGridOrigin; ///< The origin's X (true) or Y (false)
    std::function<void( bool, long long )> setGridOrigin;
    std::function<void()>                  filterChanged; ///< Tell the Selection Filter pane its state moved
    std::function<wxString( long long )>   formatLength;  ///< A length in internal units, in the user's units
};

/// The row keys, which the tests and the UI cases name.
namespace PCB_DOCUMENT_KEYS
{
inline const wxString FILTER_ALL = wxS( "filter.all" );
inline const wxString FILTER_LOCKED = wxS( "filter.locked" );
inline const wxString FILTER_FOOTPRINTS = wxS( "filter.footprints" );
inline const wxString FILTER_TEXT = wxS( "filter.text" );
inline const wxString FILTER_TRACKS = wxS( "filter.tracks" );
inline const wxString FILTER_VIAS = wxS( "filter.vias" );
inline const wxString FILTER_PADS = wxS( "filter.pads" );
inline const wxString FILTER_GRAPHICS = wxS( "filter.graphics" );
inline const wxString FILTER_ZONES = wxS( "filter.zones" );
inline const wxString FILTER_KEEPOUTS = wxS( "filter.keepouts" );
inline const wxString FILTER_DIMENSIONS = wxS( "filter.dimensions" );
inline const wxString FILTER_POINTS = wxS( "filter.points" );
inline const wxString FILTER_GRID_ITEMS = wxS( "filter.gridItems" );
inline const wxString FILTER_OTHER = wxS( "filter.other" );
inline const wxString SNAP_GRID = wxS( "snap.grid" );
inline const wxString SNAP_LAYERS = wxS( "snap.layers" );
inline const wxString SNAP_PADS = wxS( "snap.pads" );
inline const wxString SNAP_TRACKS = wxS( "snap.tracks" );
inline const wxString SNAP_GRAPHICS = wxS( "snap.graphics" );
inline const wxString SNAP_OBJECT_GEOMETRY = wxS( "snap.objectGeometry" );
inline const wxString SNAP_CONSTRUCTION = wxS( "snap.construction" );
inline const wxString SNAP_TANGENT_NORMAL = wxS( "snap.tangentNormal" );
inline const wxString SNAP_ALIGNMENT = wxS( "snap.alignment" );
inline const wxString INFO_WIDTH = wxS( "info.width" );
inline const wxString INFO_HEIGHT = wxS( "info.height" );
inline const wxString INFO_COMPONENTS = wxS( "info.components" );
inline const wxString INFO_TOP = wxS( "info.top" );
inline const wxString INFO_BOTTOM = wxS( "info.bottom" );
inline const wxString INFO_LAYERS = wxS( "info.layers" );
inline const wxString INFO_NETS = wxS( "info.nets" );
inline const wxString GRID_CURRENT = wxS( "grid.current" );
inline const wxString GRID_VISIBLE = wxS( "grid.visible" );
inline const wxString GRID_ORIGIN_X = wxS( "grid.originX" );
inline const wxString GRID_ORIGIN_Y = wxS( "grid.originY" );
inline const wxString UNITS = wxS( "other.units" );
inline const wxString PAGE_SIZE = wxS( "other.pageSize" );
inline const wxString PAGE_WIDTH = wxS( "other.pageWidth" );
inline const wxString PAGE_HEIGHT = wxS( "other.pageHeight" );
} // namespace PCB_DOCUMENT_KEYS

/**
 * The properties of the board itself, which the Properties panel shows when nothing is selected: the Selection
 * Filter, the snap options, a light read-only summary of the board, the grid and the units.
 */
DOCUMENT_PROPERTIES BuildPcbDocumentProperties( const PCB_DOCUMENT_STORES& aStores );

#endif // PCB_DOCUMENT_PROPERTIES_H
