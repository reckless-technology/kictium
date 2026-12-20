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

#include <vector>

#include <widgets/document_property_rows.h>


#include <base_units.h>
#include <i18n_utility.h>
#include <page_info.h>
#include <project/sch_project_settings.h>
#include <settings/snap_settings.h>


namespace
{
using namespace SCH_DOCUMENT_KEYS;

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

    if( filter )
    {
        // The symbol editor's pane hides the kinds a symbol has none of, and orders the rest as these
        const std::vector<SELECTION_FILTER_KIND<SCH_SELECTION_FILTER_OPTIONS>> symbolLibraryKinds = {
            { FILTER_LOCKED, _( "Locked items" ), &SCH_SELECTION_FILTER_OPTIONS::lockedItems },
            { FILTER_PINS, _( "Pins" ), &SCH_SELECTION_FILTER_OPTIONS::pins },
            { FILTER_TEXT, _( "Text" ), &SCH_SELECTION_FILTER_OPTIONS::text },
            { FILTER_GRAPHICS, _( "Graphics" ), &SCH_SELECTION_FILTER_OPTIONS::graphics },
            { FILTER_OTHER, _( "Other items" ), &SCH_SELECTION_FILTER_OPTIONS::otherItems },
        };

        const std::vector<SELECTION_FILTER_KIND<SCH_SELECTION_FILTER_OPTIONS>> schematicKinds = {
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

        AddSelectionFilterRows( rows, filter, stores.isSymbolLibrary ? symbolLibraryKinds : schematicKinds,
                                stores.filterChanged );
    }

    // The snap and grid rows are the board editor's, in its groups and words (#841)
    if( KIGFX::GRID_SNAPPING* gridSnapping = stores.gridSnapping )
        AddSnapToGridRow( rows, gridSnapping );

    if( inference )
        AddSnapInferenceRows( rows, inference );

    AddGridRows( rows, stores.gridNames, stores.getGridIndex, stores.selectGrid, stores.getGridVisible,
                 stores.setGridVisible );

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
