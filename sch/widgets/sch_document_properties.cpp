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

#include "sch_document_properties.h"

#include <iterator>

#include <base_units.h>
#include <dialogs/panel_snapping.h>
#include <i18n_utility.h>
#include <page_info.h>
#include <project/sch_project_settings.h>
#include <settings/snap_settings.h>


namespace
{
using namespace SCH_DOCUMENT_KEYS;

const wxString filterGroup = _HKI( "Selection Filter" );
const wxString generalGroup = _HKI( "General" );
const wxString pageGroup = _HKI( "Page Options" );

const EDA_UNITS unitChoices[] = { EDA_UNITS::MM, EDA_UNITS::MILS, EDA_UNITS::INCH };


int unitIndex( EDA_UNITS aUnits )
{
    for( int ii = 0; ii < 3; ++ii )
    {
        if( unitChoices[ii] == aUnits )
            return ii;
    }

    return 0;
}
} // namespace


DOCUMENT_PROPERTIES BuildSchDocumentProperties( const SCH_DOCUMENT_STORES& aStores )
{
    using ROW = DOCUMENT_PROPERTY;

    DOCUMENT_PROPERTIES rows;

    SCH_SELECTION_FILTER_OPTIONS* filter = aStores.filter;
    SNAP_INFERENCE_SETTINGS*      inference = aStores.inference;
    SCH_DOCUMENT_STORES           stores = aStores; // the closures outlive the caller's struct

    auto filterChanged = [stores]()
    {
        if( stores.filterChanged )
            stores.filterChanged();
    };

    if( filter )
    {
        rows.push_back( ROW::Bool(
                filterGroup, FILTER_ALL, _( "All items" ),
                [filter]()
                {
                    return filter->All();
                },
                [filter, filterChanged]( bool aOn )
                {
                    // All items does not touch Locked items, as the pane's own All box does
                    bool locked = filter->lockedItems;
                    filter->SetAll( aOn );
                    filter->lockedItems = locked;
                    filterChanged();
                } ) );

        struct FILTER_ROW
        {
            const wxString& key;
            wxString        label;
            bool SCH_SELECTION_FILTER_OPTIONS::* member;
        };

        // The symbol editor's pane hides the kinds a symbol has none of, and orders the rest as these
        const FILTER_ROW symbolLibraryRows[] = {
            { FILTER_LOCKED, _( "Locked items" ), &SCH_SELECTION_FILTER_OPTIONS::lockedItems },
            { FILTER_PINS, _( "Pins" ), &SCH_SELECTION_FILTER_OPTIONS::pins },
            { FILTER_TEXT, _( "Text" ), &SCH_SELECTION_FILTER_OPTIONS::text },
            { FILTER_GRAPHICS, _( "Graphics" ), &SCH_SELECTION_FILTER_OPTIONS::graphics },
            { FILTER_OTHER, _( "Other items" ), &SCH_SELECTION_FILTER_OPTIONS::otherItems },
        };

        const FILTER_ROW schematicRows[] = {
            { FILTER_LOCKED, _( "Locked items" ), &SCH_SELECTION_FILTER_OPTIONS::lockedItems },
            { FILTER_SYMBOLS, _( "Symbols" ), &SCH_SELECTION_FILTER_OPTIONS::symbols },
            { FILTER_TEXT, _( "Text" ), &SCH_SELECTION_FILTER_OPTIONS::text },
            { FILTER_WIRES, _( "Wires" ), &SCH_SELECTION_FILTER_OPTIONS::wires },
            { FILTER_LABELS, _( "Labels" ), &SCH_SELECTION_FILTER_OPTIONS::labels },
            { FILTER_PINS, _( "Pins" ), &SCH_SELECTION_FILTER_OPTIONS::pins },
            { FILTER_GRAPHICS, _( "Graphics" ), &SCH_SELECTION_FILTER_OPTIONS::graphics },
            { FILTER_IMAGES, _( "Images" ), &SCH_SELECTION_FILTER_OPTIONS::images },
            { FILTER_RULE_AREAS, _( "Rule Areas" ), &SCH_SELECTION_FILTER_OPTIONS::ruleAreas },
            { FILTER_OTHER, _( "Other items" ), &SCH_SELECTION_FILTER_OPTIONS::otherItems },
        };

        const FILTER_ROW* first =
                stores.isSymbolLibrary ? std::begin( symbolLibraryRows ) : std::begin( schematicRows );
        const FILTER_ROW* last = stores.isSymbolLibrary ? std::end( symbolLibraryRows ) : std::end( schematicRows );

        for( const FILTER_ROW* filterRow = first; filterRow != last; ++filterRow )
        {
            auto member = filterRow->member;

            rows.push_back( ROW::Bool(
                    filterGroup, filterRow->key, filterRow->label,
                    [filter, member]()
                    {
                        return filter->*member;
                    },
                    [filter, member, filterChanged]( bool aOn )
                    {
                        filter->*member = aOn;
                        filterChanged();
                    } ) );
        }
    }

    if( stores.getUnits && stores.setUnits )
    {
        wxArrayString unitLabels;
        unitLabels.Add( _( "Millimeters" ) );
        unitLabels.Add( _( "Mils" ) );
        unitLabels.Add( _( "Inches" ) );

        rows.push_back( ROW::Choice(
                generalGroup, UNITS, _( "Units" ), unitLabels,
                [stores]()
                {
                    return unitIndex( stores.getUnits() );
                },
                [stores]( int aIndex )
                {
                    if( aIndex >= 0 && aIndex < 3 )
                        stores.setUnits( unitChoices[aIndex] );
                } ) );
    }

    if( stores.getGridIndex && stores.selectGrid && stores.gridNames )
    {
        rows.push_back( ROW::Choice( generalGroup, GRID_CURRENT, _( "Grid" ), stores.gridNames(), stores.getGridIndex,
                                     stores.selectGrid ) );
    }

    if( stores.getGridVisible && stores.setGridVisible )
    {
        rows.push_back( ROW::Bool( generalGroup, GRID_VISIBLE, _( "Visible grid" ), stores.getGridVisible,
                                   stores.setGridVisible ) );
    }

    if( KIGFX::GRID_SNAPPING* gridSnapping = stores.gridSnapping )
    {
        rows.push_back( ROW::Choice(
                generalGroup, SNAP_GRID, _( "Snap to grid" ), GridSnapLabels(),
                [gridSnapping]()
                {
                    return static_cast<int>( *gridSnapping );
                },
                [gridSnapping]( int aIndex )
                {
                    if( aIndex >= 0 && aIndex <= static_cast<int>( KIGFX::GRID_SNAPPING::NEVER ) )
                        *gridSnapping = static_cast<KIGFX::GRID_SNAPPING>( aIndex );
                } ) );
    }

    if( inference )
    {
        rows.push_back( ROW::Bool(
                generalGroup, SNAP_OBJECT_GEOMETRY, _( "Snap to object geometry" ),
                [inference]()
                {
                    return inference->objectGeometry;
                },
                [inference]( bool aOn )
                {
                    inference->objectGeometry = aOn;
                } ) );
        rows.push_back( ROW::Bool(
                generalGroup, SNAP_CONSTRUCTION, _( "Snap to construction extensions" ),
                [inference]()
                {
                    return inference->constructionExtensions;
                },
                [inference]( bool aOn )
                {
                    inference->constructionExtensions = aOn;
                } ) );
        rows.push_back( ROW::Bool(
                generalGroup, SNAP_TANGENT_NORMAL, _( "Snap to tangent and normal contacts" ),
                [inference]()
                {
                    return inference->tangentNormal;
                },
                [inference]( bool aOn )
                {
                    inference->tangentNormal = aOn;
                } ) );
        rows.push_back( ROW::Bool(
                generalGroup, SNAP_ALIGNMENT, _( "Snap to alignment and equal spacing" ),
                [inference]()
                {
                    return inference->alignmentDistribution;
                },
                [inference]( bool aOn )
                {
                    inference->alignmentDistribution = aOn;
                } ) );
    }

    if( stores.getShowHiddenPins && stores.setShowHiddenPins )
    {
        rows.push_back( ROW::Bool( generalGroup, SHOW_HIDDEN_PINS, _( "Show hidden pins" ), stores.getShowHiddenPins,
                                   stores.setShowHiddenPins ) );
    }

    if( stores.getShowHiddenFields && stores.setShowHiddenFields )
    {
        rows.push_back( ROW::Bool( generalGroup, SHOW_HIDDEN_FIELDS, _( "Show hidden fields" ),
                                   stores.getShowHiddenFields, stores.setShowHiddenFields ) );
    }

    if( stores.getPage )
    {
        auto length = [stores]( long long aValue )
        {
            return stores.formatLength ? stores.formatLength( aValue ) : wxString::Format( wxS( "%lld" ), aValue );
        };

        // The page is changed in Page Settings, as Altium's Formatting and Size is a separate dialog
        rows.push_back( ROW::Info( pageGroup, PAGE_SIZE, _( "Sheet size" ),
                                   [stores]()
                                   {
                                       return stores.getPage().GetTypeAsString();
                                   } ) );
        rows.push_back( ROW::Info( pageGroup, PAGE_WIDTH, _( "Sheet width" ),
                                   [stores, length]()
                                   {
                                       return length( schIUScale.MilsToIU( stores.getPage().GetWidthMils() ) );
                                   } ) );
        rows.push_back( ROW::Info( pageGroup, PAGE_HEIGHT, _( "Sheet height" ),
                                   [stores, length]()
                                   {
                                       return length( schIUScale.MilsToIU( stores.getPage().GetHeightMils() ) );
                                   } ) );
        rows.push_back( ROW::Info( pageGroup, PAGE_ORIENTATION, _( "Orientation" ),
                                   [stores]()
                                   {
                                       return stores.getPage().IsPortrait() ? _( "Portrait" ) : _( "Landscape" );
                                   } ) );
    }

    return rows;
}
