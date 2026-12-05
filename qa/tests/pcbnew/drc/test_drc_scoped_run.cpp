/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * A scoped DRC run is the batch providers run on a set of items, for on-line DRC.  It must report
 * exactly the violations a batch run reports that involve an item of the scope: no fewer, or
 * on-line DRC misses a violation, and no more, or the two disagree about what a violation is.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcbnew_utils/board_test_utils.h>

#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <drc/drc_test_provider.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>
#include <zone.h>


namespace
{

/// A violation as a marker would carry it: the code, its items in order, the layer, the place and the text
struct VIOLATION_RECORD
{
    std::string       text;
    std::vector<KIID> ids;

    bool operator<( const VIOLATION_RECORD& aOther ) const { return text < aOther.text; }
};


struct SCOPED_DRC_FIXTURE
{
    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;

    /// How many comparisons had a batch violation to find, and how many violations they found in all
    int m_scopesWithViolations = 0;
    int m_violationsCompared = 0;

    DRC_ENGINE& engine() { return *m_board->GetDesignSettings().m_DRCEngine; }

    void load( const wxString& aRelativePath )
    {
        KI_TEST::LoadBoard( m_settingsManager, aRelativePath, m_board );

        // No cap, so that neither run stops counting at a limit the other has not reached
        engine().SetViolationLimit( 10000000 );
    }

    /// The violations of the providers that can take a scope, from one run
    std::vector<VIOLATION_RECORD> record( const std::function<void()>& aRun )
    {
        std::vector<VIOLATION_RECORD> records;

        engine().SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                     const std::function<void( PCB_MARKER* )>& )
                {
                    DRC_TEST_PROVIDER* provider = aItem->GetViolatingTest();

                    if( !provider || !provider->SupportsItemScope() )
                        return;

                    VIOLATION_RECORD record;
                    record.ids = aItem->GetIDs();

                    std::string ids;

                    for( const KIID& id : record.ids )
                        ids += " " + id.AsStdString();

                    record.text = std::to_string( aItem->GetErrorCode() ) + ids + " layer " + std::to_string( aLayer )
                                  + " at " + std::to_string( aPosition.x ) + "," + std::to_string( aPosition.y ) + " "
                                  + aItem->GetErrorMessage( false ).ToStdString() + " rule "
                                  + ( aItem->GetViolatingRule() ? aItem->GetViolatingRule()->m_Name.ToStdString()
                                                                : std::string() );
                    records.push_back( record );
                } );

        aRun();
        engine().ClearViolationHandler();

        std::sort( records.begin(), records.end() );
        return records;
    }

    std::vector<VIOLATION_RECORD> batch( bool aReportAllTrackErrors = true )
    {
        return record(
                [&]()
                {
                    engine().RunTests( EDA_UNITS::MM, aReportAllTrackErrors, false );
                } );
    }

    /// A scoped run, after the cache reset every commit makes
    std::vector<VIOLATION_RECORD> scoped( const std::vector<BOARD_ITEM*>& aScope, bool aReportAllTrackErrors = true )
    {
        m_board->IncrementTimeStamp();

        return record(
                [&]()
                {
                    engine().RunScopedTests( EDA_UNITS::MM, aScope, aReportAllTrackErrors );
                } );
    }

    /// Check that @p aScoped is exactly the part of @p aBatch that involves an item of @p aScope
    void checkScopedEqualsBatch( const std::vector<VIOLATION_RECORD>& aBatch,
                                 const std::vector<VIOLATION_RECORD>& aScoped, const std::vector<BOARD_ITEM*>& aScope,
                                 const std::string& aContext )
    {
        DRC_ITEM_SCOPE                scope( aScope );
        std::vector<VIOLATION_RECORD> expected;

        for( const VIOLATION_RECORD& violation : aBatch )
        {
            if( std::any_of( violation.ids.begin(), violation.ids.end(),
                             [&]( const KIID& id )
                             {
                                 return scope.ContainsId( id );
                             } ) )
            {
                expected.push_back( violation );
            }
        }

        std::vector<VIOLATION_RECORD> missed;
        std::vector<VIOLATION_RECORD> extra;

        if( !expected.empty() )
            ++m_scopesWithViolations;

        m_violationsCompared += static_cast<int>( expected.size() );

        std::set_difference( expected.begin(), expected.end(), aScoped.begin(), aScoped.end(),
                             std::back_inserter( missed ) );
        std::set_difference( aScoped.begin(), aScoped.end(), expected.begin(), expected.end(),
                             std::back_inserter( extra ) );

        BOOST_TEST_CONTEXT( aContext << ": " << expected.size() << " expected, " << aScoped.size() << " scoped" )
        {
            for( const VIOLATION_RECORD& violation : missed )
                BOOST_TEST_MESSAGE( "missed by the scoped run: " << violation.text );

            for( const VIOLATION_RECORD& violation : extra )
                BOOST_TEST_MESSAGE( "not in the batch run: " << violation.text );

            BOOST_CHECK_MESSAGE( missed.empty(), missed.size() << " violations the batch found were missed" );
            BOOST_CHECK_MESSAGE( extra.empty(), extra.size() << " violations the batch did not find" );
        }
    }

    /// Every item a scope can name: tracks, vias, footprints, pads, zones and copper drawings
    std::vector<BOARD_ITEM*> scopeCandidates()
    {
        std::vector<BOARD_ITEM*> candidates;

        for( PCB_TRACK* track : m_board->Tracks() )
            candidates.push_back( track );

        for( FOOTPRINT* footprint : m_board->Footprints() )
        {
            candidates.push_back( footprint );

            for( PAD* pad : footprint->Pads() )
                candidates.push_back( pad );
        }

        for( ZONE* zone : m_board->Zones() )
            candidates.push_back( zone );

        for( BOARD_ITEM* drawing : m_board->Drawings() )
        {
            if( drawing->IsOnCopperLayer() )
                candidates.push_back( drawing );
        }

        return candidates;
    }

    /// Move a few footprints and tracks at random, so the board has violations of every copper kind
    void disturb( std::mt19937& aRandom, int aCount )
    {
        std::uniform_int_distribution<int> offset( pcbIUScale.mmToIU( -1.0 ), pcbIUScale.mmToIU( 1.0 ) );

        for( int ii = 0; ii < aCount; ++ii )
        {
            if( !m_board->Footprints().empty() )
            {
                std::uniform_int_distribution<size_t> pick( 0, m_board->Footprints().size() - 1 );
                m_board->Footprints()[pick( aRandom )]->Move( VECTOR2I( offset( aRandom ), offset( aRandom ) ) );
            }

            if( !m_board->Tracks().empty() )
            {
                std::uniform_int_distribution<size_t> pick( 0, m_board->Tracks().size() - 1 );
                m_board->Tracks()[pick( aRandom )]->Move( VECTOR2I( offset( aRandom ), offset( aRandom ) ) );
            }
        }
    }

    /**
     * Fifty seeded random scopes on the board as it stands, each checked against one batch run.  Half
     * the picks are items a batch violation names, so that most scopes have something to find.
     */
    void checkRandomScopes( std::mt19937& aRandom, const std::string& aBoardName, bool aReportAllTrackErrors )
    {
        std::vector<VIOLATION_RECORD> batchViolations = batch( aReportAllTrackErrors );
        std::vector<BOARD_ITEM*>      candidates = scopeCandidates();
        std::vector<BOARD_ITEM*>      violating;

        BOOST_TEST_MESSAGE( aBoardName << ": " << batchViolations.size() << " batch violations" );

        for( const VIOLATION_RECORD& violation : batchViolations )
        {
            for( const KIID& id : violation.ids )
            {
                if( BOARD_ITEM* item = m_board->ResolveItem( id, true ) )
                    violating.push_back( item );
            }
        }

        BOOST_REQUIRE( !candidates.empty() );

        std::uniform_int_distribution<int> scopeSize( 1, 4 );
        std::bernoulli_distribution        fromViolations( 0.5 );

        for( int scopeIndex = 0; scopeIndex < 50; ++scopeIndex )
        {
            std::vector<BOARD_ITEM*> scope;
            int                      size = scopeSize( aRandom );

            for( int ii = 0; ii < size; ++ii )
            {
                const std::vector<BOARD_ITEM*>& source =
                        ( !violating.empty() && fromViolations( aRandom ) ) ? violating : candidates;
                std::uniform_int_distribution<size_t> pick( 0, source.size() - 1 );

                scope.push_back( source[pick( aRandom )] );
            }

            checkScopedEqualsBatch( batchViolations, scoped( scope, aReportAllTrackErrors ), scope,
                                    aBoardName + " scope " + std::to_string( scopeIndex ) );
        }
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRCScopedRun )


// A scope names its items and, through a footprint, the footprint's own pads, drawings and fields.
BOOST_AUTO_TEST_CASE( ScopeTakesAFootprintsChildren )
{
    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    PAD*       pad = new PAD( footprint );

    footprint->Add( pad );
    board.Add( footprint );

    PCB_TRACK* track = new PCB_TRACK( &board );
    board.Add( track );

    DRC_ITEM_SCOPE scope( { footprint } );

    BOOST_CHECK( scope.Contains( footprint ) );
    BOOST_CHECK( scope.Contains( pad ) );
    BOOST_CHECK( scope.ContainsId( pad->m_Uuid ) );
    BOOST_CHECK( !scope.Contains( track ) );

    std::shared_ptr<DRC_ITEM> withPad = DRC_ITEM::Create( DRCE_CLEARANCE );
    withPad->SetItems( track, pad );
    BOOST_CHECK( scope.Involves( *withPad ) );

    std::shared_ptr<DRC_ITEM> withoutPad = DRC_ITEM::Create( DRCE_TRACK_WIDTH );
    withoutPad->SetItems( track );
    BOOST_CHECK( !scope.Involves( *withoutPad ) );
}


// Fifty random scopes on each of three boards with violations of every copper kind.
BOOST_FIXTURE_TEST_CASE( RandomScopesEqualBatch, SCOPED_DRC_FIXTURE )
{
    const std::vector<std::pair<wxString, std::string>> boards = {
        { "../../../demos/pic_programmer/pic_programmer", "pic_programmer" },
        { "../../../demos/stickhub/StickHub", "StickHub" },
        { "../../../demos/royalblue54L_feather/RoyalBlue54L-Feather", "RoyalBlue54L-Feather" },
    };

    unsigned seed = 290;

    for( const auto& [path, name] : boards )
    {
        std::mt19937 random( seed++ );

        load( path );
        disturb( random, 6 );
        checkRandomScopes( random, name, true );
    }

    // A test that compares empty lists proves nothing
    BOOST_TEST_MESSAGE( m_scopesWithViolations << " scopes with violations, " << m_violationsCompared
                                               << " violations" );
    BOOST_CHECK_GE( m_scopesWithViolations, 75 );
}


// The same with a batch that reports only the first error of each track, as the checker can.
BOOST_FIXTURE_TEST_CASE( RandomScopesEqualBatchFirstErrorPerTrack, SCOPED_DRC_FIXTURE )
{
    std::mt19937 random( 7 );

    load( "../../../demos/pic_programmer/pic_programmer" );
    disturb( random, 6 );
    checkRandomScopes( random, "pic_programmer, first error per track", false );

    BOOST_TEST_MESSAGE( m_scopesWithViolations << " scopes with violations, " << m_violationsCompared
                                               << " violations" );
    BOOST_CHECK_GE( m_scopesWithViolations, 20 );
}


// An edit followed by a scoped run of what it changed, as on-line DRC runs it: each must agree with a batch run
// of the edited board.
BOOST_FIXTURE_TEST_CASE( ScopedRunAfterAnEditEqualsBatch, SCOPED_DRC_FIXTURE )
{
    const std::vector<std::pair<wxString, std::string>> boards = {
        { "../../../demos/pic_programmer/pic_programmer", "pic_programmer" },
        { "../../../demos/stickhub/StickHub", "StickHub" },
        { "../../../demos/royalblue54L_feather/RoyalBlue54L-Feather", "RoyalBlue54L-Feather" },
    };

    unsigned seed = 1290;

    for( const auto& [path, name] : boards )
    {
        std::mt19937 random( seed++ );

        load( path );

        std::uniform_int_distribution<int>    offset( pcbIUScale.mmToIU( -1.5 ), pcbIUScale.mmToIU( 1.5 ) );
        std::uniform_int_distribution<size_t> pickFootprint( 0, m_board->Footprints().size() - 1 );
        std::uniform_int_distribution<size_t> pickTrack( 0, m_board->Tracks().size() - 1 );

        for( int edit = 0; edit < 4; ++edit )
        {
            BOARD_ITEM* moved = nullptr;

            if( edit % 2 == 0 )
                moved = m_board->Footprints()[pickFootprint( random )];
            else
                moved = m_board->Tracks()[pickTrack( random )];

            moved->Move( VECTOR2I( offset( random ), offset( random ) ) );

            // A commit updates the connectivity, which can give a moved track the net of what it now touches
            m_board->BuildConnectivity();

            std::vector<VIOLATION_RECORD> scopedViolations = scoped( { moved } );
            checkScopedEqualsBatch( batch(), scopedViolations, { moved }, name + " edit " + std::to_string( edit ) );
        }
    }

    BOOST_TEST_MESSAGE( m_scopesWithViolations << " edits with violations, " << m_violationsCompared << " violations" );
    BOOST_CHECK_GE( m_scopesWithViolations, 4 );
}


// A run over the whole board with no scope, as on-line DRC makes after the rules editor, reports what a batch run
// reports of the providers that can take a scope, for either value of the all-track-errors flag.
BOOST_FIXTURE_TEST_CASE( AWholeBoardRunWithoutAScopeEqualsBatch, SCOPED_DRC_FIXTURE )
{
    const std::vector<std::pair<wxString, std::string>> boards = {
        { "../../../demos/pic_programmer/pic_programmer", "pic_programmer" },
        { "../../../demos/stickhub/StickHub", "StickHub" },
        { "../../../demos/royalblue54L_feather/RoyalBlue54L-Feather", "RoyalBlue54L-Feather" },
        { "npth_own_copper/npth_own_copper", "npth_own_copper" },
    };

    std::unordered_set<int> allCodes;

    for( int code = DRCE_FIRST; code <= DRCE_LAST; ++code )
        allCodes.insert( code );

    unsigned seed = 2290;
    size_t   compared = 0;

    for( const auto& [path, name] : boards )
    {
        std::mt19937 random( seed++ );

        load( path );
        disturb( random, 6 );

        for( bool reportAllTrackErrors : { true, false } )
        {
            std::vector<VIOLATION_RECORD> expected = batch( reportAllTrackErrors );
            std::vector<VIOLATION_RECORD> whole = record(
                    [&]()
                    {
                        m_board->IncrementTimeStamp();
                        engine().RunWholeBoardTests( EDA_UNITS::MM, reportAllTrackErrors, allCodes );
                    } );

            BOOST_CHECK( engine().GetItemScope() == nullptr );

            BOOST_TEST_CONTEXT( name << ( reportAllTrackErrors ? ", all track errors" : ", first error per track" ) )
            {
                BOOST_REQUIRE_EQUAL( whole.size(), expected.size() );

                for( size_t ii = 0; ii < whole.size(); ++ii )
                    BOOST_CHECK_EQUAL( whole[ii].text, expected[ii].text );
            }

            compared += expected.size();
        }
    }

    BOOST_TEST_MESSAGE( compared << " violations compared" );
    BOOST_CHECK_GT( compared, 100u );
}


// Outside a scoped run, the engine has no scope and reports every violation as before.
BOOST_FIXTURE_TEST_CASE( BatchRunHasNoScope, SCOPED_DRC_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer" );

    BOOST_CHECK( engine().GetItemScope() == nullptr );

    PCB_TRACK* track = m_board->Tracks().front();
    scoped( { track } );

    BOOST_CHECK( engine().GetItemScope() == nullptr );
}


BOOST_AUTO_TEST_SUITE_END()
