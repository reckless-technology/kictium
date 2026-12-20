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

#include <board.h>
#include <project/board_project_settings.h>
#include <settings/snap_settings.h>
#include <widgets/pcb_document_properties.h>

using namespace PCB_DOCUMENT_KEYS;

namespace
{
/// The real stores the rows edit, and the frame-owned state the hooks stand in for
struct FIXTURE
{
    BOARD                        board;
    PCB_SELECTION_FILTER_OPTIONS filter;
    MAGNETIC_SETTINGS            magnetic;
    SNAP_INFERENCE_SETTINGS      inference;
    KIGFX::GRID_SNAPPING         gridSnapping = KIGFX::GRID_SNAPPING::ALWAYS;
    EDA_UNITS                    units = EDA_UNITS::MM;
    int                          gridIndex = 2;
    bool                         gridVisible = true;
    int                          filterNotices = 0;

    PCB_DOCUMENT_STORES Stores()
    {
        PCB_DOCUMENT_STORES stores;
        stores.board = &board;
        stores.filter = &filter;
        stores.magnetic = &magnetic;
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

    DOCUMENT_PROPERTIES Rows() { return BuildPcbDocumentProperties( Stores() ); }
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


BOOST_AUTO_TEST_SUITE( PcbDocumentProperties )


BOOST_AUTO_TEST_CASE( EditingAFilterRowChangesTheSelectionFilter )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    struct CASE
    {
        const wxString& key;
        bool PCB_SELECTION_FILTER_OPTIONS::* member;
    };

    const CASE cases[] = { { FILTER_LOCKED, &PCB_SELECTION_FILTER_OPTIONS::lockedItems },
                           { FILTER_FOOTPRINTS, &PCB_SELECTION_FILTER_OPTIONS::footprints },
                           { FILTER_TEXT, &PCB_SELECTION_FILTER_OPTIONS::text },
                           { FILTER_TRACKS, &PCB_SELECTION_FILTER_OPTIONS::tracks },
                           { FILTER_VIAS, &PCB_SELECTION_FILTER_OPTIONS::vias },
                           { FILTER_PADS, &PCB_SELECTION_FILTER_OPTIONS::pads },
                           { FILTER_GRAPHICS, &PCB_SELECTION_FILTER_OPTIONS::graphics },
                           { FILTER_ZONES, &PCB_SELECTION_FILTER_OPTIONS::zones },
                           { FILTER_KEEPOUTS, &PCB_SELECTION_FILTER_OPTIONS::keepouts },
                           { FILTER_DIMENSIONS, &PCB_SELECTION_FILTER_OPTIONS::dimensions },
                           { FILTER_POINTS, &PCB_SELECTION_FILTER_OPTIONS::points },
                           { FILTER_GRID_ITEMS, &PCB_SELECTION_FILTER_OPTIONS::gridItems },
                           { FILTER_OTHER, &PCB_SELECTION_FILTER_OPTIONS::otherItems } };

    for( const CASE& item : cases )
    {
        BOOST_TEST_CONTEXT( item.key )
        {
            int before = fixture.filterNotices;

            row( rows, item.key ).setBool( false );
            BOOST_CHECK( !( fixture.filter.*item.member ) );
            BOOST_CHECK( !row( rows, item.key ).getBool() );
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
    BOOST_CHECK( !row( rows, FILTER_ALL ).getBool() );

    row( rows, FILTER_ALL ).setBool( true );
    BOOST_CHECK( fixture.filter.All() );
    BOOST_CHECK( row( rows, FILTER_ALL ).getBool() );
}


BOOST_AUTO_TEST_CASE( SnapRowsEditTheSnapSettings )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    row( rows, SNAP_GRID ).setIndex( 2 );
    BOOST_CHECK( fixture.gridSnapping == KIGFX::GRID_SNAPPING::NEVER );

    row( rows, SNAP_LAYERS ).setIndex( 1 );
    BOOST_CHECK( fixture.magnetic.allLayers );
    row( rows, SNAP_LAYERS ).setIndex( 0 );
    BOOST_CHECK( !fixture.magnetic.allLayers );

    row( rows, SNAP_PADS ).setIndex( 2 );
    BOOST_CHECK( fixture.magnetic.pads == MAGNETIC_OPTIONS::CAPTURE_ALWAYS );
    row( rows, SNAP_PADS ).setIndex( 0 );
    BOOST_CHECK( fixture.magnetic.pads == MAGNETIC_OPTIONS::NO_EFFECT );

    row( rows, SNAP_TRACKS ).setIndex( 1 );
    BOOST_CHECK( fixture.magnetic.tracks == MAGNETIC_OPTIONS::CAPTURE_CURSOR_IN_TRACK_TOOL );

    row( rows, SNAP_GRAPHICS ).setIndex( 1 );
    BOOST_CHECK( fixture.magnetic.graphics );

    row( rows, SNAP_OBJECT_GEOMETRY ).setBool( false );
    row( rows, SNAP_CONSTRUCTION ).setBool( false );
    row( rows, SNAP_TANGENT_NORMAL ).setBool( true );
    row( rows, SNAP_ALIGNMENT ).setBool( true );
    BOOST_CHECK( !fixture.inference.objectGeometry );
    BOOST_CHECK( !fixture.inference.constructionExtensions );
    BOOST_CHECK( fixture.inference.tangentNormal );
    BOOST_CHECK( fixture.inference.alignmentDistribution );
}


BOOST_AUTO_TEST_CASE( GridAndUnitsRowsGoThroughTheFramesPaths )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    row( rows, GRID_CURRENT ).setIndex( 0 );
    BOOST_CHECK_EQUAL( fixture.gridIndex, 0 );

    row( rows, GRID_VISIBLE ).setBool( false );
    BOOST_CHECK( !fixture.gridVisible );

    row( rows, UNITS ).setIndex( 1 );
    BOOST_CHECK( fixture.units == EDA_UNITS::MILS );
    row( rows, UNITS ).setIndex( 2 );
    BOOST_CHECK( fixture.units == EDA_UNITS::INCH );
}


BOOST_AUTO_TEST_CASE( ChangingASettingElsewhereChangesWhatTheRowsRead )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    // What the Selection Filter pane, the Preferences snapping page, the grid box and the Units menu do
    fixture.filter.tracks = false;
    fixture.magnetic.allLayers = true;
    fixture.magnetic.pads = MAGNETIC_OPTIONS::CAPTURE_ALWAYS;
    fixture.inference.tangentNormal = true;
    fixture.gridSnapping = KIGFX::GRID_SNAPPING::WITH_GRID;
    fixture.units = EDA_UNITS::INCH;
    fixture.gridIndex = 1;
    fixture.gridVisible = false;

    BOOST_CHECK( !row( rows, FILTER_TRACKS ).getBool() );
    BOOST_CHECK( !row( rows, FILTER_ALL ).getBool() );
    BOOST_CHECK_EQUAL( row( rows, SNAP_LAYERS ).getIndex(), 1 );
    BOOST_CHECK_EQUAL( row( rows, SNAP_PADS ).getIndex(), 2 );
    BOOST_CHECK( row( rows, SNAP_TANGENT_NORMAL ).getBool() );
    BOOST_CHECK_EQUAL( row( rows, SNAP_GRID ).getIndex(), 1 );
    BOOST_CHECK_EQUAL( row( rows, UNITS ).getIndex(), 2 );
    BOOST_CHECK_EQUAL( row( rows, GRID_CURRENT ).getIndex(), 1 );
    BOOST_CHECK( !row( rows, GRID_VISIBLE ).getBool() );
}


BOOST_AUTO_TEST_CASE( BoardInformationIsReadOnly )
{
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    for( const wxString& key :
         { INFO_WIDTH, INFO_HEIGHT, INFO_COMPONENTS, INFO_TOP, INFO_BOTTOM, INFO_LAYERS, INFO_NETS } )
    {
        BOOST_CHECK( row( rows, key ).IsReadOnly() );
    }

    BOOST_CHECK_EQUAL( row( rows, INFO_COMPONENTS ).getText(), wxString( "0" ) );
    BOOST_CHECK_EQUAL( row( rows, INFO_NETS ).getText(), wxString( "0" ) );
}


BOOST_AUTO_TEST_CASE( EveryRowHasAKeyOfItsOwn )
{
    // The panel finds a row by its key (#806); the fixture gives every store, so every optional row is built
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    BOOST_CHECK( !rows.empty() );
    BOOST_CHECK_EQUAL( FirstDuplicateDocumentKey( rows ), wxString() );
}


BOOST_AUTO_TEST_SUITE_END()
