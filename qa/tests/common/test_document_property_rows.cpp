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

#include <settings/snap_settings.h>
#include <widgets/document_property_rows.h>

#include <vector>

// The rows the board's and the schematic's document properties share (#841): one builder, so the two editors show
// the same groups, words and behavior, the board editor's.

namespace
{
/// A Selection Filter's options as each editor's are: some kinds, Locked items, and All over them
struct FILTER_OPTIONS
{
    bool lockedItems = false;
    bool wires = true;
    bool text = true;

    bool All() const { return wires && text; }

    void SetAll( bool aOn )
    {
        lockedItems = aOn;
        wires = aOn;
        text = aOn;
    }
};


const DOCUMENT_PROPERTY* find( const DOCUMENT_PROPERTIES& aRows, const wxString& aKey )
{
    for( const DOCUMENT_PROPERTY& candidate : aRows )
    {
        if( candidate.key == aKey )
            return &candidate;
    }

    return nullptr;
}
} // namespace


BOOST_AUTO_TEST_SUITE( DocumentPropertyRows )


BOOST_AUTO_TEST_CASE( TheSelectionFilterRowsAreAllItemsThenEachKind )
{
    const wxString wiresKey = wxS( "filter.wires" );
    const wxString textKey = wxS( "filter.text" );

    FILTER_OPTIONS filter;
    int            notices = 0;

    DOCUMENT_PROPERTIES rows;
    AddSelectionFilterRows<FILTER_OPTIONS>(
            rows, &filter,
            { { DOCUMENT_ROW_KEYS::FILTER_LOCKED, wxS( "Locked items" ), &FILTER_OPTIONS::lockedItems },
              { wiresKey, wxS( "Wires" ), &FILTER_OPTIONS::wires },
              { textKey, wxS( "Text" ), &FILTER_OPTIONS::text } },
            [&]()
            {
                notices++;
            } );

    BOOST_REQUIRE_EQUAL( rows.size(), 4u );
    BOOST_CHECK_EQUAL( rows[0].key, DOCUMENT_ROW_KEYS::FILTER_ALL );
    BOOST_CHECK_EQUAL( rows[1].key, DOCUMENT_ROW_KEYS::FILTER_LOCKED );
    BOOST_CHECK_EQUAL( rows[2].key, wiresKey );
    BOOST_CHECK_EQUAL( rows[3].key, textKey );

    for( const DOCUMENT_PROPERTY& each : rows )
    {
        BOOST_CHECK_EQUAL( each.group, wxS( "Selection Filter" ) );
        BOOST_CHECK( each.kind == DOCUMENT_PROPERTY::KIND::BOOL );
    }

    // A kind's row reads and writes its option, and tells the pane
    rows[2].setBool( false );
    BOOST_CHECK( !filter.wires );
    BOOST_CHECK( !rows[2].getBool() );
    BOOST_CHECK( !rows[0].getBool() );
    BOOST_CHECK_EQUAL( notices, 1 );

    // All items switches every kind but Locked items
    rows[0].setBool( true );
    BOOST_CHECK( filter.wires && filter.text );
    BOOST_CHECK( !filter.lockedItems );
    BOOST_CHECK_EQUAL( notices, 2 );

    filter.lockedItems = true;
    rows[0].setBool( false );
    BOOST_CHECK( !filter.wires && !filter.text );
    BOOST_CHECK( filter.lockedItems );
}


BOOST_AUTO_TEST_CASE( TheSnapRowsHaveTheBoardEditorsGroupAndWords )
{
    KIGFX::GRID_SNAPPING    gridSnapping = KIGFX::GRID_SNAPPING::ALWAYS;
    SNAP_INFERENCE_SETTINGS inference;

    DOCUMENT_PROPERTIES rows;
    AddSnapToGridRow( rows, &gridSnapping );
    AddSnapInferenceRows( rows, &inference );

    struct EXPECTED
    {
        const wxString& key;
        wxString        label;
    };

    const EXPECTED expected[] = {
        { DOCUMENT_ROW_KEYS::SNAP_GRID, wxS( "Snap to grid" ) },
        { DOCUMENT_ROW_KEYS::SNAP_OBJECT_GEOMETRY, wxS( "Object geometry" ) },
        { DOCUMENT_ROW_KEYS::SNAP_CONSTRUCTION, wxS( "Construction extensions" ) },
        { DOCUMENT_ROW_KEYS::SNAP_TANGENT_NORMAL, wxS( "Tangent and normal contacts" ) },
        { DOCUMENT_ROW_KEYS::SNAP_ALIGNMENT, wxS( "Alignment and equal spacing" ) },
    };

    BOOST_REQUIRE_EQUAL( rows.size(), std::size( expected ) );

    for( size_t i = 0; i < rows.size(); ++i )
    {
        BOOST_CHECK_EQUAL( rows[i].key, expected[i].key );
        BOOST_CHECK_EQUAL( rows[i].label, expected[i].label );
        BOOST_CHECK_EQUAL( rows[i].group, wxS( "Snap Options" ) );
    }

    // Snap to grid: its choice is the setting's value, and an index past the last is refused
    BOOST_CHECK_EQUAL( rows[0].getIndex(), static_cast<int>( KIGFX::GRID_SNAPPING::ALWAYS ) );
    rows[0].setIndex( static_cast<int>( KIGFX::GRID_SNAPPING::NEVER ) );
    BOOST_CHECK( gridSnapping == KIGFX::GRID_SNAPPING::NEVER );
    rows[0].setIndex( static_cast<int>( KIGFX::GRID_SNAPPING::NEVER ) + 1 );
    BOOST_CHECK( gridSnapping == KIGFX::GRID_SNAPPING::NEVER );

    // Each inference row reads and writes its own setting
    bool SNAP_INFERENCE_SETTINGS::* const members[] = { &SNAP_INFERENCE_SETTINGS::objectGeometry,
                                                        &SNAP_INFERENCE_SETTINGS::constructionExtensions,
                                                        &SNAP_INFERENCE_SETTINGS::tangentNormal,
                                                        &SNAP_INFERENCE_SETTINGS::alignmentDistribution };

    for( size_t i = 0; i < std::size( members ); ++i )
    {
        const DOCUMENT_PROPERTY& inferenceRow = rows[i + 1];
        const bool               was = inference.*members[i];

        inferenceRow.setBool( !was );
        BOOST_CHECK_EQUAL( inference.*members[i], !was );
        BOOST_CHECK_EQUAL( inferenceRow.getBool(), !was );
    }
}


BOOST_AUTO_TEST_CASE( TheGridRowsComeWithTheirStores )
{
    int  gridIndex = 1;
    bool isGridVisible = true;

    DOCUMENT_PROPERTIES rows;
    AddGridRows(
            rows,
            []()
            {
                wxArrayString names;
                names.Add( wxS( "a" ) );
                names.Add( wxS( "b" ) );
                return names;
            },
            [&]()
            {
                return gridIndex;
            },
            [&]( int aIndex )
            {
                gridIndex = aIndex;
            },
            [&]()
            {
                return isGridVisible;
            },
            [&]( bool aIsVisible )
            {
                isGridVisible = aIsVisible;
            } );

    const DOCUMENT_PROPERTY* grid = find( rows, DOCUMENT_ROW_KEYS::GRID_CURRENT );
    const DOCUMENT_PROPERTY* visible = find( rows, DOCUMENT_ROW_KEYS::GRID_VISIBLE );
    BOOST_REQUIRE( grid && visible );

    BOOST_CHECK_EQUAL( grid->group, wxS( "Grid" ) );
    BOOST_CHECK_EQUAL( grid->label, wxS( "Grid" ) );
    BOOST_CHECK_EQUAL( grid->choices.GetCount(), 2u );
    BOOST_CHECK_EQUAL( visible->group, wxS( "Grid" ) );
    BOOST_CHECK_EQUAL( visible->label, wxS( "Visible grid" ) );

    grid->setIndex( 0 );
    visible->setBool( false );
    BOOST_CHECK_EQUAL( gridIndex, 0 );
    BOOST_CHECK( !isGridVisible );

    // No stores: no rows
    DOCUMENT_PROPERTIES none;
    AddGridRows( none, nullptr, nullptr, nullptr, nullptr, nullptr );
    BOOST_CHECK( none.empty() );
}


BOOST_AUTO_TEST_SUITE_END()
