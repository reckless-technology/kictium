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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <page_info.h>
#include <project/sch_project_settings.h>
#include <settings/snap_settings.h>
#include <widgets/sch_document_properties.h>

#include <vector>

using namespace SCH_DOCUMENT_KEYS;

namespace
{
struct FIXTURE
{
    PAGE_INFO                    page = PAGE_INFO( PAGE_SIZE_TYPE::A4 );
    SCH_SELECTION_FILTER_OPTIONS filter;
    SNAP_INFERENCE_SETTINGS      inference;
    KIGFX::GRID_SNAPPING         gridSnapping = KIGFX::GRID_SNAPPING::ALWAYS;
    EDA_UNITS                    units = EDA_UNITS::MM;
    int                          gridIndex = 2;
    bool                         gridVisible = true;
    int                          filterNotices = 0;

    SCH_DOCUMENT_STORES Stores()
    {
        SCH_DOCUMENT_STORES stores;
        stores.getPage = [this]() -> const PAGE_INFO&
        {
            return page;
        };
        stores.filter = &filter;
        stores.inference = &inference;
        stores.gridSnapping = &gridSnapping;
        stores.getUnits = [this]()
        {
            return units;
        };
        stores.setUnits = [this]( EDA_UNITS aUnits )
        {
            units = aUnits;
        };
        stores.gridNames = []()
        {
            wxArrayString names;
            names.Add( "a" );
            names.Add( "b" );
            names.Add( "c" );
            return names;
        };
        stores.getGridIndex = [this]()
        {
            return gridIndex;
        };
        stores.selectGrid = [this]( int aIndex )
        {
            gridIndex = aIndex;
        };
        stores.getGridVisible = [this]()
        {
            return gridVisible;
        };
        stores.setGridVisible = [this]( bool aVisible )
        {
            gridVisible = aVisible;
        };
        stores.filterChanged = [this]()
        {
            filterNotices++;
        };
        return stores;
    }

    DOCUMENT_PROPERTIES Rows() { return BuildSchDocumentProperties( Stores() ); }
};


const DOCUMENT_PROPERTY& row( const DOCUMENT_PROPERTIES& aRows, const wxString& aKey )
{
    for( const DOCUMENT_PROPERTY& candidate : aRows )
    {
        if( candidate.key == aKey )
            return candidate;
    }

    BOOST_FAIL( "no row " + aKey.ToStdString() );
    return aRows.front();
}
} // namespace


BOOST_AUTO_TEST_SUITE( SchDocumentProperties )


BOOST_AUTO_TEST_CASE( EditingAFilterRowChangesTheSelectionFilter )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    struct CASE
    {
        const wxString& key;
        bool SCH_SELECTION_FILTER_OPTIONS::* member;
    };

    const CASE cases[] = { { FILTER_LOCKED, &SCH_SELECTION_FILTER_OPTIONS::lockedItems },
                           { FILTER_SYMBOLS, &SCH_SELECTION_FILTER_OPTIONS::symbols },
                           { FILTER_TEXT, &SCH_SELECTION_FILTER_OPTIONS::text },
                           { FILTER_WIRES, &SCH_SELECTION_FILTER_OPTIONS::wires },
                           { FILTER_LABELS, &SCH_SELECTION_FILTER_OPTIONS::labels },
                           { FILTER_PINS, &SCH_SELECTION_FILTER_OPTIONS::pins },
                           { FILTER_GRAPHICS, &SCH_SELECTION_FILTER_OPTIONS::graphics },
                           { FILTER_IMAGES, &SCH_SELECTION_FILTER_OPTIONS::images },
                           { FILTER_RULE_AREAS, &SCH_SELECTION_FILTER_OPTIONS::ruleAreas },
                           { FILTER_OTHER, &SCH_SELECTION_FILTER_OPTIONS::otherItems } };

    for( const CASE& item : cases )
    {
        BOOST_TEST_CONTEXT( item.key )
        {
            int before = fixture.filterNotices;

            row( rows, item.key ).setBool( false );
            BOOST_CHECK( !( fixture.filter.*item.member ) );
            BOOST_CHECK_EQUAL( fixture.filterNotices, before + 1 );

            row( rows, item.key ).setBool( true );
            BOOST_CHECK( fixture.filter.*item.member );
        }
    }
}


BOOST_AUTO_TEST_CASE( AllItemsSwitchesEveryKindButLockedItems )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    fixture.filter.lockedItems = true;
    row( rows, FILTER_ALL ).setBool( false );

    BOOST_CHECK( !fixture.filter.Any() );
    BOOST_CHECK( fixture.filter.lockedItems );

    row( rows, FILTER_ALL ).setBool( true );
    BOOST_CHECK( fixture.filter.All() );
}


BOOST_AUTO_TEST_CASE( GeneralRowsEditTheRealSettings )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    row( rows, SNAP_GRID ).setIndex( 2 );
    BOOST_CHECK( fixture.gridSnapping == KIGFX::GRID_SNAPPING::NEVER );

    row( rows, SNAP_OBJECT_GEOMETRY ).setBool( false );
    row( rows, SNAP_CONSTRUCTION ).setBool( false );
    row( rows, SNAP_TANGENT_NORMAL ).setBool( true );
    row( rows, SNAP_ALIGNMENT ).setBool( true );
    BOOST_CHECK( !fixture.inference.objectGeometry );
    BOOST_CHECK( !fixture.inference.constructionExtensions );
    BOOST_CHECK( fixture.inference.tangentNormal );
    BOOST_CHECK( fixture.inference.alignmentDistribution );

    row( rows, GRID_CURRENT ).setIndex( 0 );
    BOOST_CHECK_EQUAL( fixture.gridIndex, 0 );

    row( rows, GRID_VISIBLE ).setBool( false );
    BOOST_CHECK( !fixture.gridVisible );

    row( rows, UNITS ).setIndex( 1 );
    BOOST_CHECK( fixture.units == EDA_UNITS::MILS );
}


BOOST_AUTO_TEST_CASE( ChangingASettingElsewhereChangesWhatTheRowsRead )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    fixture.filter.wires = false;
    fixture.inference.alignmentDistribution = true;
    fixture.gridSnapping = KIGFX::GRID_SNAPPING::WITH_GRID;
    fixture.units = EDA_UNITS::INCH;
    fixture.gridIndex = 1;
    fixture.gridVisible = false;

    BOOST_CHECK( !row( rows, FILTER_WIRES ).getBool() );
    BOOST_CHECK( !row( rows, FILTER_ALL ).getBool() );
    BOOST_CHECK( row( rows, SNAP_ALIGNMENT ).getBool() );
    BOOST_CHECK_EQUAL( row( rows, SNAP_GRID ).getIndex(), 1 );
    BOOST_CHECK_EQUAL( row( rows, UNITS ).getIndex(), 2 );
    BOOST_CHECK_EQUAL( row( rows, GRID_CURRENT ).getIndex(), 1 );
    BOOST_CHECK( !row( rows, GRID_VISIBLE ).getBool() );
}


BOOST_AUTO_TEST_CASE( TheSymbolEditorsLibraryOptionsHaveItsViewRowsAndNoPage )
{
    FIXTURE fixture;
    bool    showHiddenPins = false;
    bool    showHiddenFields = true;

    SCH_DOCUMENT_STORES stores;
    stores.isSymbolLibrary = true;
    stores.filter = &fixture.filter;
    stores.gridSnapping = &fixture.gridSnapping;
    stores.filterChanged = [&]()
    {
        fixture.filterNotices++;
    };
    stores.getShowHiddenPins = [&]()
    {
        return showHiddenPins;
    };
    stores.setShowHiddenPins = [&]( bool aShow )
    {
        showHiddenPins = aShow;
    };
    stores.getShowHiddenFields = [&]()
    {
        return showHiddenFields;
    };
    stores.setShowHiddenFields = [&]( bool aShow )
    {
        showHiddenFields = aShow;
    };

    DOCUMENT_PROPERTIES rows = BuildSchDocumentProperties( stores );

    BOOST_CHECK( !row( rows, SHOW_HIDDEN_PINS ).getBool() );
    row( rows, SHOW_HIDDEN_PINS ).setBool( true );
    BOOST_CHECK( showHiddenPins );
    BOOST_CHECK( row( rows, SHOW_HIDDEN_FIELDS ).getBool() );
    row( rows, SHOW_HIDDEN_FIELDS ).setBool( false );
    BOOST_CHECK( !showHiddenFields );

    // A symbol has no sheet: no page rows
    for( const DOCUMENT_PROPERTY& candidate : rows )
        BOOST_CHECK( !candidate.key.StartsWith( wxS( "page." ) ) );

    // The Selection Filter rows are the symbol editor's pane's, in its order
    std::vector<wxString> filterKeys;

    for( const DOCUMENT_PROPERTY& candidate : rows )
    {
        if( candidate.key.StartsWith( wxS( "filter." ) ) )
            filterKeys.push_back( candidate.key );
    }

    std::vector<wxString> expectedKeys = { FILTER_ALL,  FILTER_LOCKED,   FILTER_PINS,
                                           FILTER_TEXT, FILTER_GRAPHICS, FILTER_OTHER };
    BOOST_CHECK_EQUAL_COLLECTIONS( filterKeys.begin(), filterKeys.end(), expectedKeys.begin(), expectedKeys.end() );

    // And they write the filter the symbol editor's selection tool reads, telling its pane
    fixture.filter.pins = true;
    row( rows, FILTER_PINS ).setBool( false );
    BOOST_CHECK( !fixture.filter.pins );
    BOOST_CHECK_EQUAL( fixture.filterNotices, 1 );

    // The schematic editor's stores give no View rows
    DOCUMENT_PROPERTIES schematicRows = fixture.Rows();

    for( const DOCUMENT_PROPERTY& candidate : schematicRows )
        BOOST_CHECK( candidate.key != SHOW_HIDDEN_PINS && candidate.key != SHOW_HIDDEN_FIELDS );
}


BOOST_AUTO_TEST_CASE( PageRowsAreReadOnlyAndFollowThePage )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    BOOST_CHECK( row( rows, PAGE_SIZE ).IsReadOnly() );
    BOOST_CHECK_EQUAL( row( rows, PAGE_SIZE ).getText(), wxString( "A4" ) );

    fixture.page = PAGE_INFO( PAGE_SIZE_TYPE::A3 );
    BOOST_CHECK_EQUAL( row( rows, PAGE_SIZE ).getText(), wxString( "A3" ) );
}


// The snap and grid rows carry the board editor's groups and words, as Jonny chose (#841), and the groups come in
// the board editor's order, Selection Filter, Snap Options, Grid, before the schematic's own General and Page Options
BOOST_AUTO_TEST_CASE( TheSnapAndGridRowsHaveTheBoardEditorsGroupsAndWords )
{
    FIXTURE                   fixture;
    const DOCUMENT_PROPERTIES rows = fixture.Rows();

    struct EXPECTED
    {
        const wxString& key;
        const wxString& group;
        wxString        label;
    };

    const EXPECTED expected[] = {
        { FILTER_ALL, DOCUMENT_ROW_GROUPS::SELECTION_FILTER, wxS( "All items" ) },
        { SNAP_GRID, DOCUMENT_ROW_GROUPS::SNAP, wxS( "Snap to grid" ) },
        { SNAP_OBJECT_GEOMETRY, DOCUMENT_ROW_GROUPS::SNAP, wxS( "Object geometry" ) },
        { SNAP_CONSTRUCTION, DOCUMENT_ROW_GROUPS::SNAP, wxS( "Construction extensions" ) },
        { SNAP_TANGENT_NORMAL, DOCUMENT_ROW_GROUPS::SNAP, wxS( "Tangent and normal contacts" ) },
        { SNAP_ALIGNMENT, DOCUMENT_ROW_GROUPS::SNAP, wxS( "Alignment and equal spacing" ) },
        { GRID_CURRENT, DOCUMENT_ROW_GROUPS::GRID, wxS( "Grid" ) },
        { GRID_VISIBLE, DOCUMENT_ROW_GROUPS::GRID, wxS( "Visible grid" ) },
    };

    for( const EXPECTED& each : expected )
    {
        const DOCUMENT_PROPERTY& found = row( rows, each.key );
        BOOST_CHECK_EQUAL( found.group, each.group );
        BOOST_CHECK_EQUAL( found.label, each.label );
    }

    BOOST_CHECK_EQUAL( DOCUMENT_ROW_GROUPS::SELECTION_FILTER, wxS( "Selection Filter" ) );
    BOOST_CHECK_EQUAL( DOCUMENT_ROW_GROUPS::SNAP, wxS( "Snap Options" ) );
    BOOST_CHECK_EQUAL( DOCUMENT_ROW_GROUPS::GRID, wxS( "Grid" ) );

    // Each group's rows together, the groups in order
    std::vector<wxString> groups;

    for( const DOCUMENT_PROPERTY& each : rows )
    {
        if( groups.empty() || groups.back() != each.group )
            groups.push_back( each.group );
    }

    const std::vector<wxString> order = { wxS( "Selection Filter" ), wxS( "Snap Options" ), wxS( "Grid" ),
                                          wxS( "General" ), wxS( "Page Options" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( groups.begin(), groups.end(), order.begin(), order.end() );
}


BOOST_AUTO_TEST_CASE( EveryRowHasAKeyOfItsOwn )
{
    // The panel finds a row by its key (#806): the schematic's rows and the symbol editor's, with every optional row
    FIXTURE fixture;
    bool    isShown = true;

    for( bool isSymbolLibrary : { false, true } )
    {
        SCH_DOCUMENT_STORES stores = fixture.Stores();
        stores.isSymbolLibrary = isSymbolLibrary;
        stores.getShowHiddenPins = [&]()
        {
            return isShown;
        };
        stores.setShowHiddenPins = [&]( bool aShow )
        {
            isShown = aShow;
        };
        stores.getShowHiddenFields = [&]()
        {
            return isShown;
        };
        stores.setShowHiddenFields = [&]( bool aShow )
        {
            isShown = aShow;
        };

        DOCUMENT_PROPERTIES rows = BuildSchDocumentProperties( stores );

        BOOST_TEST_CONTEXT( ( isSymbolLibrary ? "symbol library" : "schematic" ) )
        {
            BOOST_CHECK( !rows.empty() );
            BOOST_CHECK_EQUAL( FirstDuplicateDocumentKey( rows ), wxString() );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
