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
#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <settings/settings_manager.h>
#include <tools/board_session_mark.h>
#include <tools/edit_tool.h>
#include <zone_settings.h>

#include <memory>
#include <optional>
#include <vector>

// Values a tool remembers from one use to the next start again when a board is loaded: a newly loaded board starts
// from its own (#831). A new BOARD object is a new board even when it is the same file loaded again; a board seen
// before is not, so switching back to a footprint editor tab that is open keeps the values.

namespace
{
const char* const FIRST_BOARD = "issue18";
const char* const SECOND_BOARD = "vme-wren";


struct BOARDS
{
    /// \a aRelPath loaded into a board of its own, with a settings manager of its own
    std::unique_ptr<BOARD> Load( const char* aRelPath )
    {
        m_settingsManagers.push_back( std::make_unique<SETTINGS_MANAGER>() );
        std::unique_ptr<BOARD> board;
        KI_TEST::LoadBoard( *m_settingsManagers.back(), aRelPath, board );
        BOOST_REQUIRE( board );
        return board;
    }

    std::vector<std::unique_ptr<SETTINGS_MANAGER>> m_settingsManagers;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( BoardSessionMark, BOARDS )


BOOST_AUTO_TEST_CASE( ANewBoardObjectIsANewBoardEvenFromTheSameFile )
{
    std::unique_ptr<BOARD> first = Load( FIRST_BOARD );
    std::unique_ptr<BOARD> second = Load( SECOND_BOARD );
    std::unique_ptr<BOARD> firstAgain = Load( FIRST_BOARD ); // File > Revert, or reopening it

    BOARD_SESSION_MARK mark;

    BOOST_CHECK( !mark.TakeIsNewBoard( nullptr ) );
    BOOST_CHECK( mark.TakeIsNewBoard( first.get() ) );
    BOOST_CHECK( !mark.TakeIsNewBoard( first.get() ) ); // the same board, as a rules-only reload sees it
    BOOST_CHECK( mark.TakeIsNewBoard( second.get() ) );

    // Back to the first, the same object, as a switch to a footprint editor tab already open is: not new
    BOOST_CHECK( !mark.TakeIsNewBoard( first.get() ) );
    BOOST_CHECK( !mark.TakeIsNewBoard( second.get() ) );

    // The first board's file loaded again is a new object: new
    BOOST_CHECK( mark.TakeIsNewBoard( firstAgain.get() ) );
    BOOST_CHECK( !mark.TakeIsNewBoard( nullptr ) );
    BOOST_CHECK( !mark.TakeIsNewBoard( firstAgain.get() ) );
}


// What DRAWING_TOOL::Reset and DrawZone do with the last pour's settings: remembered from pour to pour on one board,
// dropped for the next, whose first pour takes that board's own defaults
BOOST_AUTO_TEST_CASE( ThePourSettingsOfOneBoardAreNotOfferedForTheNext )
{
    std::unique_ptr<BOARD> first = Load( FIRST_BOARD );
    std::unique_ptr<BOARD> second = Load( SECOND_BOARD );

    BOARD_SESSION_MARK           mark;
    std::optional<ZONE_SETTINGS> lastPourSettings;

    auto reset = [&]( BOARD* aBoard )
    {
        if( mark.TakeIsNewBoard( aBoard ) )
            lastPourSettings.reset();
    };

    auto firstPourSettings = [&]( BOARD* aBoard )
    {
        return lastPourSettings ? *lastPourSettings : aBoard->GetDesignSettings().GetDefaultZoneSettings();
    };

    const int secondDefault = second->GetDesignSettings().GetDefaultZoneSettings().m_ZoneClearance;
    const int chosen = secondDefault + pcbIUScale.mmToIU( 0.37 );

    reset( first.get() );
    lastPourSettings = first->GetDesignSettings().GetDefaultZoneSettings();
    lastPourSettings->m_ZoneClearance = chosen;

    // The same board: kept from pour to pour
    reset( first.get() );
    BOOST_CHECK_EQUAL( firstPourSettings( first.get() ).m_ZoneClearance, chosen );

    // The next board: its own
    reset( second.get() );
    BOOST_CHECK_EQUAL( firstPourSettings( second.get() ).m_ZoneClearance, secondDefault );
}


BOOST_AUTO_TEST_CASE( EveryEditToolValueIsBackToItsDefaultAfterANewBoard )
{
    using V = EDIT_TOOL_SESSION_VALUES;

    // The defaults are what they were before #831
    BOOST_CHECK_EQUAL( V::TRACK_FILLET_RADIUS, 0 );
    BOOST_CHECK_EQUAL( V::LINE_FILLET_RADIUS, pcbIUScale.mmToIU( 1 ) );
    BOOST_CHECK_EQUAL( V::SIMPLIFY_TOLERANCE, pcbIUScale.mmToIU( 3 ) );
    BOOST_CHECK_EQUAL( V::HEAL_TOLERANCE, pcbIUScale.mmToIU( 3 ) );
    BOOST_CHECK_EQUAL( V::DOGBONE_RADIUS, pcbIUScale.mmToIU( 1 ) );
    BOOST_CHECK( V::DOES_DOGBONE_ADD_SLOTS );
    BOOST_CHECK_EQUAL( V::CHAMFER_SETBACK, pcbIUScale.mmToIU( 1 ) );

    std::unique_ptr<BOARD> first = Load( FIRST_BOARD );
    std::unique_ptr<BOARD> second = Load( SECOND_BOARD );

    V values;
    values.FollowBoard( first.get() );

    values.trackFilletRadius = pcbIUScale.mmToIU( 0.5 );
    values.lineFilletRadius = pcbIUScale.mmToIU( 2 );
    values.simplifyTolerance = pcbIUScale.mmToIU( 0.1 );
    values.healTolerance = pcbIUScale.mmToIU( 0.2 );
    values.dogboneRadius = pcbIUScale.mmToIU( 0.4 );
    values.doesDogboneAddSlots = false;
    values.chamferSetback = pcbIUScale.mmToIU( 0.3 );

    // The same board: each kept
    values.FollowBoard( first.get() );
    BOOST_CHECK_EQUAL( values.trackFilletRadius, pcbIUScale.mmToIU( 0.5 ) );
    BOOST_CHECK_EQUAL( values.lineFilletRadius, pcbIUScale.mmToIU( 2 ) );
    BOOST_CHECK_EQUAL( values.simplifyTolerance, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK_EQUAL( values.healTolerance, pcbIUScale.mmToIU( 0.2 ) );
    BOOST_CHECK_EQUAL( values.dogboneRadius, pcbIUScale.mmToIU( 0.4 ) );
    BOOST_CHECK( !values.doesDogboneAddSlots );
    BOOST_CHECK_EQUAL( values.chamferSetback, pcbIUScale.mmToIU( 0.3 ) );

    // The next board: each back to its default
    values.FollowBoard( second.get() );
    BOOST_CHECK_EQUAL( values.trackFilletRadius, V::TRACK_FILLET_RADIUS );
    BOOST_CHECK_EQUAL( values.lineFilletRadius, V::LINE_FILLET_RADIUS );
    BOOST_CHECK_EQUAL( values.simplifyTolerance, V::SIMPLIFY_TOLERANCE );
    BOOST_CHECK_EQUAL( values.healTolerance, V::HEAL_TOLERANCE );
    BOOST_CHECK_EQUAL( values.dogboneRadius, V::DOGBONE_RADIUS );
    BOOST_CHECK_EQUAL( values.doesDogboneAddSlots, V::DOES_DOGBONE_ADD_SLOTS );
    BOOST_CHECK_EQUAL( values.chamferSetback, V::CHAMFER_SETBACK );

    // Back to the first board's tab, still open: the values stay as they are now, not as they were on it
    values.trackFilletRadius = pcbIUScale.mmToIU( 0.6 );
    values.chamferSetback = pcbIUScale.mmToIU( 0.7 );
    values.FollowBoard( first.get() );
    BOOST_CHECK_EQUAL( values.trackFilletRadius, pcbIUScale.mmToIU( 0.6 ) );
    BOOST_CHECK_EQUAL( values.chamferSetback, pcbIUScale.mmToIU( 0.7 ) );
}


BOOST_AUTO_TEST_SUITE_END()
