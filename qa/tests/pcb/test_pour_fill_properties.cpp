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
#include <set>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/pour_fill_properties.h>
#include <zone_pour_state.h>
#include <zone_settings.h>

// The fill fields of a paused polygon pour's Properties panel (#298), as Altium's: each style's own fields, the rows
// for every style, and how Altium's fields map onto a zone's settings.

namespace
{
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


std::set<wxString> shownKeys( const DOCUMENT_PROPERTIES& aRows )
{
    std::set<wxString> keys;

    for( const DOCUMENT_PROPERTY& candidate : aRows )
    {
        if( candidate.IsShown() )
            keys.insert( candidate.key );
    }

    return keys;
}


struct FIXTURE
{
    ZONE_SETTINGS settings;
    int           changes = 0;

    DOCUMENT_PROPERTIES Rows()
    {
        POUR_FILL_STORES stores;
        stores.draft = &settings;
        stores.changed = [this]()
        {
            changes++;
        };
        stores.formatLength = []( long long aLength )
        {
            return wxString::Format( wxS( "%lld" ), aLength );
        };
        stores.formatArea = []( long long aArea )
        {
            return wxString::Format( wxS( "%lld" ), aArea );
        };
        stores.parseArea = []( const wxString& aText ) -> long long
        {
            long long value = 0;
            aText.ToLongLong( &value );
            return value;
        };
        stores.arcApproximation = []()
        {
            return wxString( wxS( "0.005 mm" ) );
        };

        return BuildPourFillProperties( wxS( "Polygon Pour" ), stores );
    }
};
} // namespace


BOOST_AUTO_TEST_SUITE( PourFillProperties )


BOOST_AUTO_TEST_CASE( EachStyleShowsItsOwnFieldsAndTheCommonOnes )
{
    FIXTURE                  fixture;
    DOCUMENT_PROPERTIES      rows = fixture.Rows();
    const std::set<wxString> common = { POUR_FILL_KEYS::FILL_STYLE, POUR_FILL_KEYS::POUR_OVER,
                                        POUR_FILL_KEYS::DEAD_COPPER, POUR_FILL_KEYS::VOID_ROTATION };

    auto expect = [&]( std::set<wxString> aOwn )
    {
        aOwn.insert( common.begin(), common.end() );
        std::set<wxString> shown = shownKeys( rows );
        BOOST_CHECK_EQUAL_COLLECTIONS( shown.begin(), shown.end(), aOwn.begin(), aOwn.end() );
    };

    // The style is chosen through its row, and the rows follow with no rebuild
    row( rows, POUR_FILL_KEYS::FILL_STYLE ).setIndex( static_cast<int>( POLYGON_POURS::POUR_FILL_STYLE::SOLID ) );
    expect( { POUR_FILL_KEYS::REMOVE_ISLANDS, POUR_FILL_KEYS::ISLAND_AREA, POUR_FILL_KEYS::ARC_APPROXIMATION,
              POUR_FILL_KEYS::REMOVE_NECKS, POUR_FILL_KEYS::NECK_WIDTH } );

    row( rows, POUR_FILL_KEYS::FILL_STYLE ).setIndex( static_cast<int>( POLYGON_POURS::POUR_FILL_STYLE::HATCHED ) );
    expect( { POUR_FILL_KEYS::HATCH_WIDTH, POUR_FILL_KEYS::HATCH_GRID, POUR_FILL_KEYS::PAD_SURROUND,
              POUR_FILL_KEYS::HATCH_MODE, POUR_FILL_KEYS::MIN_PRIMITIVE } );

    row( rows, POUR_FILL_KEYS::FILL_STYLE ).setIndex( static_cast<int>( POLYGON_POURS::POUR_FILL_STYLE::NONE ) );
    expect( { POUR_FILL_KEYS::OUTLINE_WIDTH, POUR_FILL_KEYS::PAD_SURROUND, POUR_FILL_KEYS::MIN_PRIMITIVE } );

    BOOST_CHECK_EQUAL( fixture.changes, 3 );
    BOOST_CHECK( row( rows, POUR_FILL_KEYS::VOID_ROTATION ).IsReadOnly() );
    BOOST_CHECK( row( rows, POUR_FILL_KEYS::VOID_ROTATION ).toolTip.Contains( wxS( "#704" ) ) );
    BOOST_CHECK( row( rows, POUR_FILL_KEYS::OUTLINE_WIDTH ).IsReadOnly() );
}


BOOST_AUTO_TEST_CASE( HatchedFieldsAreAltiumsWidthGridSurroundModeAndMinimum )
{
    FIXTURE fixture;
    fixture.settings.m_HatchThickness = 200000;
    fixture.settings.m_HatchGap = 300000;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    // Grid Size is the pitch: a line and a gap
    BOOST_CHECK_EQUAL( row( rows, POUR_FILL_KEYS::HATCH_GRID ).getLength(), 500000 );
    row( rows, POUR_FILL_KEYS::HATCH_GRID ).setLength( 800000 );
    BOOST_CHECK_EQUAL( fixture.settings.m_HatchGap, 600000 );

    // A new Track Width keeps the grid
    row( rows, POUR_FILL_KEYS::HATCH_WIDTH ).setLength( 300000 );
    BOOST_CHECK_EQUAL( fixture.settings.m_HatchThickness, 300000 );
    BOOST_CHECK_EQUAL( POLYGON_POURS::HatchGridSize( fixture.settings ), 800000 );

    // The four hatch modes, as the pour's own dialog sets them
    row( rows, POUR_FILL_KEYS::HATCH_MODE ).setIndex( static_cast<int>( POLYGON_POURS::HATCH_MODE::DEGREES_45 ) );
    BOOST_CHECK_EQUAL( fixture.settings.m_HatchOrientation.AsDegrees(), 45.0 );
    BOOST_CHECK( fixture.settings.m_hatchFillLines == HATCH_FILL_LINES::GRID );
    row( rows, POUR_FILL_KEYS::HATCH_MODE ).setIndex( static_cast<int>( POLYGON_POURS::HATCH_MODE::VERTICAL ) );
    BOOST_CHECK( fixture.settings.m_hatchFillLines == HATCH_FILL_LINES::VERTICAL );
    BOOST_CHECK_EQUAL( row( rows, POUR_FILL_KEYS::HATCH_MODE ).getIndex(),
                       static_cast<int>( POLYGON_POURS::HATCH_MODE::VERTICAL ) );

    row( rows, POUR_FILL_KEYS::PAD_SURROUND ).setIndex( 1 );
    BOOST_CHECK( fixture.settings.m_isSurroundingPadsWithOctagons );
    row( rows, POUR_FILL_KEYS::MIN_PRIMITIVE ).setLength( 76200 );
    BOOST_CHECK_EQUAL( fixture.settings.m_minPrimitiveLength, 76200 );
}


BOOST_AUTO_TEST_CASE( IslandsNecksDeadCopperAndPourOverAreThePoursOwnSettings )
{
    FIXTURE fixture;
    fixture.settings.SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    row( rows, POUR_FILL_KEYS::REMOVE_ISLANDS ).setBool( true );
    BOOST_CHECK( fixture.settings.GetIslandRemovalMode() == ISLAND_REMOVAL_MODE::AREA );
    row( rows, POUR_FILL_KEYS::ISLAND_AREA ).setText( wxS( "1612900" ) );
    BOOST_CHECK_EQUAL( fixture.settings.GetMinIslandArea(), 1612900 );

    // Dead copper removed is KiCad's Always, whatever the islands' box says
    row( rows, POUR_FILL_KEYS::DEAD_COPPER ).setBool( true );
    BOOST_CHECK( fixture.settings.GetIslandRemovalMode() == ISLAND_REMOVAL_MODE::ALWAYS );
    row( rows, POUR_FILL_KEYS::DEAD_COPPER ).setBool( false );
    BOOST_CHECK( fixture.settings.GetIslandRemovalMode() == ISLAND_REMOVAL_MODE::NEVER );

    // Necks: the width kept while unticked comes back when ticked
    row( rows, POUR_FILL_KEYS::NECK_WIDTH ).setLength( 254000 );
    row( rows, POUR_FILL_KEYS::REMOVE_NECKS ).setBool( true );
    BOOST_CHECK_EQUAL( fixture.settings.m_ZoneMinThickness, 254000 );
    row( rows, POUR_FILL_KEYS::REMOVE_NECKS ).setBool( false );
    BOOST_CHECK( !POLYGON_POURS::IsRemovingNecks( fixture.settings.m_ZoneMinThickness ) );
    row( rows, POUR_FILL_KEYS::REMOVE_NECKS ).setBool( true );
    BOOST_CHECK_EQUAL( fixture.settings.m_ZoneMinThickness, 254000 );

    row( rows, POUR_FILL_KEYS::POUR_OVER ).setIndex( static_cast<int>( POUR_OVER::SAME_NET_POURS_ONLY ) );
    BOOST_CHECK( fixture.settings.GetPourOver() == POUR_OVER::SAME_NET_POURS_ONLY );
}


BOOST_AUTO_TEST_CASE( TheFillIsCopiedWholeAndNothingElse )
{
    ZONE_SETTINGS from;
    POLYGON_POURS::SetFillStyle( from, POLYGON_POURS::POUR_FILL_STYLE::HATCHED );
    from.m_HatchThickness = 123;
    from.m_HatchGap = 456;
    from.m_ZoneMinThickness = 789;
    from.m_hatchFillLines = HATCH_FILL_LINES::HORIZONTAL;
    from.m_isSurroundingPadsWithOctagons = true;
    from.m_minPrimitiveLength = 321;
    from.SetIslandRemovalMode( ISLAND_REMOVAL_MODE::AREA );
    from.SetMinIslandArea( 1000 );
    from.SetPourOver( POUR_OVER::NO_SAME_NET_OBJECTS );
    from.m_Name = wxS( "From" );

    ZONE_SETTINGS to;
    to.m_Name = wxS( "To" );
    POLYGON_POURS::CopyPourFill( from, to );

    BOOST_CHECK( POLYGON_POURS::FillStyleOf( to ) == POLYGON_POURS::POUR_FILL_STYLE::HATCHED );
    BOOST_CHECK_EQUAL( to.m_HatchThickness, 123 );
    BOOST_CHECK_EQUAL( to.m_HatchGap, 456 );
    BOOST_CHECK_EQUAL( to.m_ZoneMinThickness, 789 );
    BOOST_CHECK( to.m_hatchFillLines == HATCH_FILL_LINES::HORIZONTAL );
    BOOST_CHECK( to.m_isSurroundingPadsWithOctagons );
    BOOST_CHECK_EQUAL( to.m_minPrimitiveLength, 321 );
    BOOST_CHECK( to.GetIslandRemovalMode() == ISLAND_REMOVAL_MODE::AREA );
    BOOST_CHECK_EQUAL( to.GetMinIslandArea(), 1000 );
    BOOST_CHECK( to.GetPourOver() == POUR_OVER::NO_SAME_NET_OBJECTS );
    BOOST_CHECK_EQUAL( to.m_Name, wxString( wxS( "To" ) ) ); // not a fill field
}


BOOST_AUTO_TEST_SUITE_END()
