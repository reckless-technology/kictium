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
#include <utility>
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
        stores.parseArea = []( const wxString& aText ) -> std::optional<long long>
        {
            long long value = 0;

            if( !aText.ToLongLong( &value ) )
                return std::nullopt;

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
                                        POUR_FILL_KEYS::DEAD_COPPER };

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

    // Altium's Optimal Void Rotation is dropped (#704): no row for it
    for( const DOCUMENT_PROPERTY& candidate : rows )
        BOOST_CHECK( !candidate.label.Contains( wxS( "Void Rotation" ) ) );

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

    // A text that is no area is refused with the row's own message, and the area kept (#883)
    const DOCUMENT_PROPERTY& islandArea = row( rows, POUR_FILL_KEYS::ISLAND_AREA );
    BOOST_REQUIRE( islandArea.isTextValid );
    BOOST_CHECK( islandArea.isTextValid( wxS( "2000000" ) ) );
    BOOST_CHECK( !islandArea.isTextValid( wxS( "abc" ) ) );
    BOOST_CHECK( islandArea.invalidTextMessage == wxS( "Invalid area." ) );
    islandArea.setText( wxS( "abc" ) );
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


BOOST_AUTO_TEST_CASE( FillStyleAndHatchModeAreSegmentedAndEachSegmentSetsItsOwn )
{
    using PRESENTATION = DOCUMENT_PROPERTY::PRESENTATION;

    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    // Altium's buttons (#760): Fill Style and Hatch Mode one per choice, Pour Over a list across the whole row
    BOOST_CHECK( row( rows, POUR_FILL_KEYS::FILL_STYLE ).presentation == PRESENTATION::SEGMENTED );
    BOOST_CHECK( row( rows, POUR_FILL_KEYS::HATCH_MODE ).presentation == PRESENTATION::SEGMENTED );
    BOOST_CHECK( row( rows, POUR_FILL_KEYS::POUR_OVER ).presentation == PRESENTATION::WIDE_LIST );

    for( const DOCUMENT_PROPERTY& candidate : rows )
    {
        bool isFullWidth = candidate.key == POUR_FILL_KEYS::FILL_STYLE || candidate.key == POUR_FILL_KEYS::HATCH_MODE
                           || candidate.key == POUR_FILL_KEYS::POUR_OVER;
        BOOST_CHECK_MESSAGE( candidate.IsFullWidth() == isFullWidth, candidate.key.ToStdString() );
    }

    // The segments in Altium's order, each choosing its own style; the fields beneath follow at once
    const DOCUMENT_PROPERTY& fillStyle = row( rows, POUR_FILL_KEYS::FILL_STYLE );
    BOOST_REQUIRE_EQUAL( fillStyle.choices.size(), 3U );
    BOOST_CHECK_EQUAL( fillStyle.choices[0], wxString( wxS( "Solid" ) ) );
    BOOST_CHECK_EQUAL( fillStyle.choices[1], wxString( wxS( "Hatched" ) ) );
    BOOST_CHECK_EQUAL( fillStyle.choices[2], wxString( wxS( "None" ) ) );

    const std::vector<std::pair<POLYGON_POURS::POUR_FILL_STYLE, wxString>> styles = {
        { POLYGON_POURS::POUR_FILL_STYLE::SOLID, POUR_FILL_KEYS::REMOVE_ISLANDS },
        { POLYGON_POURS::POUR_FILL_STYLE::HATCHED, POUR_FILL_KEYS::HATCH_GRID },
        { POLYGON_POURS::POUR_FILL_STYLE::NONE, POUR_FILL_KEYS::OUTLINE_WIDTH }
    };

    for( int segment = 0; segment < 3; ++segment )
    {
        fillStyle.setIndex( segment );
        BOOST_CHECK( POLYGON_POURS::FillStyleOf( fixture.settings ) == styles[segment].first );
        BOOST_CHECK_EQUAL( fillStyle.getIndex(), segment );

        // Only this style's own field of the three is shown
        for( int other = 0; other < 3; ++other )
            BOOST_CHECK_EQUAL( row( rows, styles[other].second ).IsShown(), other == segment );
    }

    // Hatch Mode's four segments, as the pour's own dialog sets them
    fillStyle.setIndex( static_cast<int>( POLYGON_POURS::POUR_FILL_STYLE::HATCHED ) );
    const DOCUMENT_PROPERTY& hatchMode = row( rows, POUR_FILL_KEYS::HATCH_MODE );
    BOOST_REQUIRE_EQUAL( hatchMode.choices.size(), 4U );
    BOOST_CHECK_EQUAL( hatchMode.choices[0], wxString( wxS( "90 Degree" ) ) );
    BOOST_CHECK_EQUAL( hatchMode.choices[3], wxString( wxS( "Vertical" ) ) );

    // and their short forms, for a pane too narrow for the names; Fill Style's names are short already
    BOOST_REQUIRE_EQUAL( hatchMode.shortChoices.size(), hatchMode.choices.size() );
    BOOST_CHECK_EQUAL( hatchMode.shortChoices[0], wxString::FromUTF8( "90°" ) );
    BOOST_CHECK_EQUAL( hatchMode.shortChoices[1], wxString::FromUTF8( "45°" ) );
    BOOST_CHECK_EQUAL( hatchMode.shortChoices[2], wxString( wxS( "Horiz." ) ) );
    BOOST_CHECK_EQUAL( hatchMode.shortChoices[3], wxString( wxS( "Vert." ) ) );
    BOOST_CHECK( fillStyle.shortChoices.empty() );

    struct HATCH
    {
        HATCH_FILL_LINES lines;
        double           degrees; ///< the orientation, where the mode sets it
    };

    const std::vector<HATCH> hatches = { { HATCH_FILL_LINES::GRID, 0.0 },
                                         { HATCH_FILL_LINES::GRID, 45.0 },
                                         { HATCH_FILL_LINES::HORIZONTAL, -1.0 },
                                         { HATCH_FILL_LINES::VERTICAL, -1.0 } };

    for( int segment = 3; segment >= 0; --segment )
    {
        hatchMode.setIndex( segment );
        BOOST_CHECK( fixture.settings.m_hatchFillLines == hatches[segment].lines );

        if( hatches[segment].degrees >= 0.0 )
            BOOST_CHECK_EQUAL( fixture.settings.m_HatchOrientation.AsDegrees(), hatches[segment].degrees );

        BOOST_CHECK_EQUAL( hatchMode.getIndex(), segment );
    }

    // A segment out of range changes nothing
    int changes = fixture.changes;
    fillStyle.setIndex( 3 );
    hatchMode.setIndex( -1 );
    BOOST_CHECK_EQUAL( fixture.changes, changes );
}


BOOST_AUTO_TEST_CASE( OutlineVerticesAreNumberedFromOneInTheUsersUnits )
{
    POUR_OUTLINE_FORMATS formats;
    formats.x = []( int aX )
    {
        return wxString::Format( wxS( "x%d" ), aX );
    };
    formats.y = []( int aY )
    {
        return wxString::Format( wxS( "y%d" ), aY );
    };
    formats.angle = []( double aDegrees )
    {
        return wxString::Format( wxS( "%g deg" ), aDegrees );
    };

    std::vector<VECTOR2I> corners = { VECTOR2I( 100, -200 ), VECTOR2I( 300, 400 ) };

    std::vector<std::vector<wxString>> rows = PourOutlineVertexRows( corners, formats );
    BOOST_REQUIRE_EQUAL( rows.size(), 2U );
    BOOST_REQUIRE_EQUAL( rows[0].size(), 4U );
    BOOST_CHECK_EQUAL( rows[0][0], wxString( wxS( "1" ) ) );
    BOOST_CHECK_EQUAL( rows[0][1], wxString( wxS( "x100" ) ) );
    BOOST_CHECK_EQUAL( rows[0][2], wxString( wxS( "y-200" ) ) );
    BOOST_CHECK_EQUAL( rows[0][3], wxString( wxS( "0 deg" ) ) ); // placement makes straight corners only
    BOOST_CHECK_EQUAL( rows[1][0], wxString( wxS( "2" ) ) );
    BOOST_CHECK_EQUAL( rows[1][1], wxString( wxS( "x300" ) ) );
    BOOST_CHECK_EQUAL( rows[1][2], wxString( wxS( "y400" ) ) );

    // The table reads the corners each time it is refreshed, so it follows the corners placed
    DOCUMENT_TABLE table = BuildPourOutlineTable(
            [&corners]()
            {
                return corners;
            },
            formats );

    BOOST_CHECK_EQUAL( table.key, POUR_FILL_KEYS::OUTLINE_VERTICES );
    BOOST_CHECK_EQUAL( table.title, wxString( wxS( "Outline Vertices" ) ) );
    BOOST_REQUIRE_EQUAL( table.columns.size(), 4U );
    BOOST_CHECK_EQUAL( table.columns[0], wxString( wxS( "Index" ) ) );
    BOOST_CHECK_EQUAL( table.columns[3], wxString( wxS( "Arc Angle" ) ) );
    BOOST_CHECK_EQUAL( table.getRows().size(), 2U );

    corners.push_back( VECTOR2I( 0, 0 ) );
    BOOST_CHECK_EQUAL( table.getRows().size(), 3U );

    corners.clear();
    BOOST_CHECK( table.getRows().empty() );
}


BOOST_AUTO_TEST_CASE( EveryRowHasAKeyOfItsOwn )
{
    // The panel finds a row by its key (#806); every fill style's rows are in the set, shown or not
    FIXTURE             fixture;
    DOCUMENT_PROPERTIES rows = fixture.Rows();

    BOOST_CHECK( !rows.empty() );
    BOOST_CHECK_EQUAL( FirstDuplicateDocumentKey( rows ), wxString() );
}


BOOST_AUTO_TEST_SUITE_END()
