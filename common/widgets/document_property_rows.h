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

#ifndef DOCUMENT_PROPERTY_ROWS_H
#define DOCUMENT_PROPERTY_ROWS_H

#include <functional>
#include <vector>

#include <wx/arrstr.h>
#include <wx/intl.h>
#include <wx/string.h>

#include <gal/gal_display_options.h>
#include <i18n_utility.h>
#include <widgets/document_properties.h>

struct SNAP_INFERENCE_SETTINGS;

/**
 * The rows the board's and the schematic's document properties share (#841): the Selection Filter, the snap options
 * both editors have, and the grid. Each editor's Properties panel shows them in the same groups with the same words,
 * the board editor's; an editor adds its own rows around them.
 */

/// The groups of the shared rows, untranslated as the panel takes them
namespace DOCUMENT_ROW_GROUPS
{
inline const wxString SELECTION_FILTER = _HKI( "Selection Filter" );
inline const wxString SNAP = _HKI( "Snap Options" );
inline const wxString GRID = _HKI( "Grid" );
} // namespace DOCUMENT_ROW_GROUPS


/// The keys of the shared rows; each editor's key namespace brings them in with a using-declaration
namespace DOCUMENT_ROW_KEYS
{
inline const wxString FILTER_ALL = wxS( "filter.all" );
inline const wxString FILTER_LOCKED = wxS( "filter.locked" );
inline const wxString SNAP_GRID = wxS( "snap.grid" );
inline const wxString SNAP_OBJECT_GEOMETRY = wxS( "snap.objectGeometry" );
inline const wxString SNAP_CONSTRUCTION = wxS( "snap.construction" );
inline const wxString SNAP_TANGENT_NORMAL = wxS( "snap.tangentNormal" );
inline const wxString SNAP_ALIGNMENT = wxS( "snap.alignment" );
inline const wxString GRID_CURRENT = wxS( "grid.current" );
inline const wxString GRID_VISIBLE = wxS( "grid.visible" );
} // namespace DOCUMENT_ROW_KEYS


/// One kind in a Selection Filter: its row's key and label, and the option it turns on and off
template <typename OPTIONS>
struct SELECTION_FILTER_KIND
{
    const wxString& key;
    wxString        label;
    bool OPTIONS::* member;
};


/**
 * The Selection Filter rows: All items, then each of \a aKinds in order, each a check box over \a aFilter. All items
 * does not touch Locked items, as the Selection Filter pane's own All box does not. \a aChanged, if given, runs after
 * every edit, so that the pane redraws its boxes.
 */
template <typename OPTIONS>
void AddSelectionFilterRows( DOCUMENT_PROPERTIES& aRows, OPTIONS* aFilter,
                             const std::vector<SELECTION_FILTER_KIND<OPTIONS>>& aKinds,
                             const std::function<void()>&                       aChanged )
{
    using ROW = DOCUMENT_PROPERTY;

    auto changed = [aChanged]()
    {
        if( aChanged )
            aChanged();
    };

    aRows.push_back( ROW::Bool(
            DOCUMENT_ROW_GROUPS::SELECTION_FILTER, DOCUMENT_ROW_KEYS::FILTER_ALL, _( "All items" ),
            [aFilter]()
            {
                return aFilter->All();
            },
            [aFilter, changed]( bool aOn )
            {
                bool locked = aFilter->lockedItems;
                aFilter->SetAll( aOn );
                aFilter->lockedItems = locked;
                changed();
            } ) );

    for( const SELECTION_FILTER_KIND<OPTIONS>& kind : aKinds )
    {
        bool OPTIONS::* member = kind.member;

        aRows.push_back( ROW::Bool(
                DOCUMENT_ROW_GROUPS::SELECTION_FILTER, kind.key, kind.label,
                [aFilter, member]()
                {
                    return aFilter->*member;
                },
                [aFilter, member, changed]( bool aOn )
                {
                    aFilter->*member = aOn;
                    changed();
                } ) );
    }
}


/// The Snap to grid row over \a aGridSnapping: always, never, or with the grid shown
void AddSnapToGridRow( DOCUMENT_PROPERTIES& aRows, KIGFX::GRID_SNAPPING* aGridSnapping );

/// The four snap inference rows over \a aInference, the options both editors' snapping has
void AddSnapInferenceRows( DOCUMENT_PROPERTIES& aRows, SNAP_INFERENCE_SETTINGS* aInference );

/// The Grid row (the grid list, each named in the user's units) and the Visible grid row, each when its stores
/// are given
void AddGridRows( DOCUMENT_PROPERTIES& aRows, const std::function<wxArrayString()>& aGridNames,
                  const std::function<int()>& aGetGridIndex, const std::function<void( int )>& aSelectGrid,
                  const std::function<bool()>& aGetGridVisible, const std::function<void( bool )>& aSetGridVisible );

#endif // DOCUMENT_PROPERTY_ROWS_H
