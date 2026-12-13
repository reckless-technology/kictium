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

/**
 * On-line DRC: after a commit, the providers of the kinds whose Online flag is set run on the items of the edit, the
 * markers of those items are replaced and every other marker is left alone.  The window's part (the timer, the box,
 * the status bar) is the UI case ui_online_drc; what is decided without a window is here.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <string>
#include <stdexcept>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_check_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_online_check.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_text.h>
#include <pcb_track.h>
#include <pcbnew_settings.h>
#include <settings/settings_manager.h>
#include <widgets/pcb_drc_run_box.h>
#include <widgets/pcb_heads_up_model.h>
#include <zone.h>


namespace
{

/// A marker as the board holds it: its code and the items it names, which is what says what it is about
std::string markerKey( const PCB_MARKER* aMarker )
{
    std::vector<std::string> ids;

    for( const KIID& id : aMarker->GetRCItem()->GetIDs() )
        ids.push_back( id.AsStdString() );

    std::sort( ids.begin(), ids.end() );

    std::string key = std::to_string( aMarker->GetRCItem()->GetErrorCode() );

    for( const std::string& id : ids )
        key += " " + id;

    return key;
}


struct ONLINE_DRC_FIXTURE
{
    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;

    DRC_ENGINE& engine() { return *m_board->GetDesignSettings().m_DRCEngine; }

    void load()
    {
        KI_TEST::LoadBoard( m_settingsManager, "../../../demos/pic_programmer/pic_programmer", m_board );

        // The demo is clean: crowd it, so that there are violations of every copper kind to replace
        std::mt19937                       random( 290 );
        std::uniform_int_distribution<int> offset( pcbIUScale.mmToIU( -1.5 ), pcbIUScale.mmToIU( 1.5 ) );

        for( FOOTPRINT* footprint : m_board->Footprints() )
            footprint->Move( VECTOR2I( offset( random ), offset( random ) ) );

        for( PCB_TRACK* track : m_board->Tracks() )
            track->Move( VECTOR2I( offset( random ), offset( random ) ) );

        m_board->BuildConnectivity();
        m_board->IncrementTimeStamp();
    }

    /// Check the whole board and make its markers the board's: the state after a batch run of the on-line kinds
    DRC_ONLINE_RESULT checkWholeBoard( DRC_ONLINE_PROGRESS& aProgress )
    {
        DRC_ONLINE_PENDING pending;
        pending.AddWholeBoard();

        DRC_ONLINE_RESULT result = DRC_ONLINE_CHECK::Collect(
                m_board.get(), engine(), EDA_UNITS::MM, pending,
                DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() ), aProgress, nullptr );
        DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), result );
        return result;
    }

    std::multiset<std::string> markerKeys()
    {
        std::multiset<std::string> keys;

        for( PCB_MARKER* marker : m_board->Markers() )
            keys.insert( markerKey( marker ) );

        return keys;
    }

    /// The footprint with the most markers on its pads
    FOOTPRINT* mostViolatedFootprint()
    {
        FOOTPRINT* best = nullptr;
        size_t     bestCount = 0;

        for( FOOTPRINT* footprint : m_board->Footprints() )
        {
            DRC_ITEM_SCOPE scope( { footprint } );
            size_t         count = 0;

            for( PCB_MARKER* marker : m_board->Markers() )
            {
                if( scope.Involves( static_cast<DRC_ITEM&>( *marker->GetRCItem() ) ) )
                    ++count;
            }

            if( count > bestCount )
            {
                best = footprint;
                bestCount = count;
            }
        }

        return best;
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRCOnlineCheck )


// The master switch ships off: on-line DRC is built and tested but a person turns it on.
BOOST_AUTO_TEST_CASE( TheMasterSwitchDefaultsToOff )
{
    PCBNEW_SETTINGS settings;

    BOOST_CHECK( !settings.m_OnlineDrc );
}


// Every kind that can run on-line is on until it is turned off, so that the switch does something when it is turned on.
BOOST_FIXTURE_TEST_CASE( KindsThatCanRunOnLineAreOnByDefault, ONLINE_DRC_FIXTURE )
{
    load();

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    BOOST_CHECK( codes.contains( DRCE_CLEARANCE ) );
    BOOST_CHECK( codes.contains( DRCE_TRACK_WIDTH ) );
    BOOST_CHECK( !codes.contains( DRCE_UNCONNECTED_ITEMS ) );
}


BOOST_AUTO_TEST_CASE( PendingKeepsIdsAndSkipsWhatCannotMatter )
{
    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    PAD*       pad = new PAD( footprint );
    footprint->Add( pad );
    board.Add( footprint );

    PCB_TEXT* silk = new PCB_TEXT( &board );
    silk->SetLayer( F_SilkS );
    board.Add( silk );

    PCB_MARKER* marker = new PCB_MARKER( DRC_ITEM::Create( DRCE_CLEARANCE ), VECTOR2I( 0, 0 ), F_Cu );
    board.Add( marker );

    DRC_ONLINE_PENDING pending;

    BOOST_CHECK( pending.IsEmpty() );

    // A marker, and text that is not on copper, are not an edit the check cares about
    BOOST_CHECK( !pending.AddEdit( { marker, silk }, {}, {} ) );
    BOOST_CHECK( pending.IsEmpty() );

    BOOST_CHECK( pending.AddEdit( {}, {}, { footprint } ) );
    BOOST_CHECK( pending.GetIds().contains( footprint->m_Uuid ) );
    BOOST_CHECK( pending.GetIds().contains( pad->m_Uuid ) );
    BOOST_CHECK( pending.GetRootIds().contains( footprint->m_Uuid ) );
    BOOST_CHECK( !pending.GetRootIds().contains( pad->m_Uuid ) );

    // The ids are copies: the item is gone and they are still there, with nothing left to dangle
    KIID footprintId = footprint->m_Uuid;
    board.Remove( footprint );
    delete footprint;

    BOOST_CHECK( pending.GetIds().contains( footprintId ) );
    BOOST_CHECK( board.ResolveItem( footprintId, true ) == nullptr );

    DRC_ONLINE_PENDING other;
    other.AddWholeBoard();
    pending.Merge( other );

    BOOST_CHECK( pending.IsWholeBoard() );

    pending.Clear();
    BOOST_CHECK( pending.IsEmpty() );
}


// The scoped run after an edit replaces the markers of the edit's items and leaves all the others as they were: the
// very same objects, and the board then holds what a run over the whole board finds.
BOOST_FIXTURE_TEST_CASE( AScopedRunReplacesOnlyTheScopesMarkers, ONLINE_DRC_FIXTURE )
{
    load();

    DRC_ONLINE_PROGRESS progress;
    DRC_ONLINE_RESULT   whole = checkWholeBoard( progress );

    BOOST_REQUIRE( whole.m_wasRun );
    BOOST_REQUIRE( !m_board->Markers().empty() );

    FOOTPRINT* moved = mostViolatedFootprint();
    BOOST_REQUIRE( moved );

    DRC_ITEM_SCOPE scope( { moved } );

    std::set<PCB_MARKER*> others;
    size_t                inScope = 0;

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        if( scope.Involves( static_cast<DRC_ITEM&>( *marker->GetRCItem() ) ) )
            ++inScope;
        else
            others.insert( marker );
    }

    BOOST_REQUIRE_GT( inScope, 0u );
    BOOST_REQUIRE( !others.empty() );

    // The commit: the footprint is moved a long way, so its violations are gone and it has new ones only by luck
    moved->Move( VECTOR2I( pcbIUScale.mmToIU( 400 ), 0 ) );
    m_board->BuildConnectivity();
    m_board->IncrementTimeStamp();

    DRC_ONLINE_PENDING pending;
    BOOST_REQUIRE( pending.AddEdit( {}, {}, { moved } ) );

    DRC_ONLINE_PROGRESS scopedProgress;
    DRC_ONLINE_RESULT result = DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, pending,
                                                          DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() ),
                                                          scopedProgress, nullptr );

    BOOST_CHECK( result.m_wasRun );
    BOOST_CHECK( !result.m_isIncomplete );
    BOOST_CHECK_EQUAL( result.m_staleMarkerIds.size(), inScope );

    // Nothing outside the scope is stale
    for( PCB_MARKER* stale : DRC_ONLINE_CHECK::MarkersStillOnBoard( m_board.get(), result.m_staleMarkerIds ) )
        BOOST_CHECK( !others.contains( stale ) );

    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), result );

    std::set<PCB_MARKER*> now( m_board->Markers().begin(), m_board->Markers().end() );

    for( PCB_MARKER* marker : others )
        BOOST_CHECK_MESSAGE( now.contains( marker ), "a marker outside the scope was replaced" );

    // What the scope's markers now say is what a run over the whole board says of the scope's items.  (Markers of
    // other items are not compared: a move can give a track another item's net, which is no edit of that track.)
    std::multiset<std::string> replaced;

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        if( scope.Involves( static_cast<DRC_ITEM&>( *marker->GetRCItem() ) ) )
            replaced.insert( markerKey( marker ) );
    }

    DRC_ONLINE_PROGRESS freshProgress;
    DRC_ONLINE_PENDING  everything;
    everything.AddWholeBoard();

    DRC_ONLINE_RESULT fresh = DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything,
                                                         DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() ),
                                                         freshProgress, nullptr );

    std::multiset<std::string> freshKeys;

    for( const std::unique_ptr<PCB_MARKER>& marker : fresh.m_newMarkers )
    {
        if( scope.Involves( static_cast<DRC_ITEM&>( *marker->GetRCItem() ) ) )
            freshKeys.insert( markerKey( marker.get() ) );
    }

    BOOST_CHECK( replaced == freshKeys );

    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), fresh );
}


// A kind whose Online flag is off does not run, and its markers are left alone by an edit.
BOOST_FIXTURE_TEST_CASE( AKindThatIsNotOnLineDoesNotRun, ONLINE_DRC_FIXTURE )
{
    load();

    DRC_ONLINE_PROGRESS progress;
    checkWholeBoard( progress );

    std::set<int> clearanceCodes;

    for( int code : DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID::CLEARANCE ).m_violationCodes )
        clearanceCodes.insert( code );

    std::set<PCB_MARKER*> clearanceMarkers;

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        if( clearanceCodes.contains( marker->GetRCItem()->GetErrorCode() ) )
            clearanceMarkers.insert( marker );
    }

    BOOST_REQUIRE( !clearanceMarkers.empty() );

    m_board->GetDesignSettings().SetRuleOnline( DRC_CHECK_SETTINGS::OnlineKey( DRC_RULE_KIND_ID::CLEARANCE ), false );

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    for( int code : clearanceCodes )
        BOOST_CHECK( !codes.contains( code ) );

    // The edit touches everything, so every clearance marker is in the scope's reach; none may be touched
    DRC_ONLINE_PENDING pending;
    pending.AddWholeBoard();

    DRC_ONLINE_PROGRESS scopedProgress;
    DRC_ONLINE_RESULT   result = DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, pending, codes,
                                                            scopedProgress, nullptr );

    for( PCB_MARKER* stale : DRC_ONLINE_CHECK::MarkersStillOnBoard( m_board.get(), result.m_staleMarkerIds ) )
        BOOST_CHECK( !clearanceMarkers.contains( stale ) );

    for( const std::unique_ptr<PCB_MARKER>& found : result.m_newMarkers )
        BOOST_CHECK( !clearanceCodes.contains( found->GetRCItem()->GetErrorCode() ) );

    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), result );

    for( PCB_MARKER* marker : clearanceMarkers )
    {
        const auto& markers = m_board->Markers();
        BOOST_CHECK( std::find( markers.begin(), markers.end(), marker ) != markers.end() );
    }

    // With no kind on-line, nothing runs at all
    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        if( DRC_CHECK_SETTINGS::CanRunOnline( kind.m_id ) )
            m_board->GetDesignSettings().SetRuleOnline( DRC_CHECK_SETTINGS::OnlineKey( kind.m_id ), false );
    }

    BOOST_CHECK( DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() ).empty() );

    DRC_ONLINE_PROGRESS idleProgress;
    DRC_ONLINE_RESULT   idle = DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, pending,
                                                          DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() ),
                                                          idleProgress, nullptr );

    BOOST_CHECK( !idle.m_wasRun );
    BOOST_CHECK( idle.m_staleMarkerIds.empty() && idle.m_newMarkers.empty() );
}


// A run that is cancelled keeps what it found and says it is incomplete; the engine is fit for the next run, which
// finds what the whole board has.
BOOST_FIXTURE_TEST_CASE( ACancelledRunKeepsWhatItFoundAndTheNextRunIsWhole, ONLINE_DRC_FIXTURE )
{
    load();

    DRC_ONLINE_PENDING everything;
    everything.AddWholeBoard();

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    DRC_ONLINE_PROGRESS cancelled;
    cancelled.SetRefreshHandler(
            [&]()
            {
                cancelled.RequestCancel();
            } );

    DRC_ONLINE_RESULT partial =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, cancelled, nullptr );

    BOOST_CHECK( partial.m_isIncomplete );
    BOOST_CHECK( engine().GetItemScope() == nullptr );

    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), partial );

    DRC_ONLINE_PROGRESS whole;
    DRC_ONLINE_RESULT   full = checkWholeBoard( whole );

    BOOST_CHECK( !full.m_isIncomplete );

    DRC_ONLINE_PROGRESS reference;
    DRC_ONLINE_RESULT   again =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, reference, nullptr );

    std::multiset<std::string> afterCancel = markerKeys();
    std::multiset<std::string> fresh;

    for( const std::unique_ptr<PCB_MARKER>& marker : again.m_newMarkers )
        fresh.insert( markerKey( marker.get() ) );

    BOOST_CHECK( afterCancel == fresh );

    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), again );
}


// Superseding: a run cancelled by a newer edit is done again with the newer edit's items added, and the board then
// holds what the whole board holds.  An item deleted before the run starts is not in the scope, and its markers go.
BOOST_FIXTURE_TEST_CASE( ASupersededRunIsDoneAgainAndADeletedItemHasNoScope, ONLINE_DRC_FIXTURE )
{
    load();

    DRC_ONLINE_PROGRESS progress;
    checkWholeBoard( progress );

    FOOTPRINT* first = mostViolatedFootprint();
    BOOST_REQUIRE( first );

    FOOTPRINT* second = nullptr;

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        if( footprint != first )
            second = footprint;
    }

    BOOST_REQUIRE( second );

    DRC_ONLINE_PENDING pending;
    BOOST_REQUIRE( pending.AddEdit( {}, {}, { first } ) );

    // The first run is superseded by a second commit before it gets anywhere
    DRC_ONLINE_PROGRESS     superseded;
    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );
    superseded.RequestCancel();

    DRC_ONLINE_RESULT stopped =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, pending, codes, superseded, nullptr );

    BOOST_CHECK( stopped.m_isIncomplete );
    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), stopped );

    // Meanwhile the first item was deleted and the second moved: only ids remain of the first
    KIID firstId = first->m_Uuid;
    m_board->Remove( first );
    delete first;

    second->Move( VECTOR2I( pcbIUScale.mmToIU( 1.0 ), 0 ) );
    m_board->BuildConnectivity();
    m_board->IncrementTimeStamp();

    DRC_ONLINE_PENDING newer;
    BOOST_REQUIRE( newer.AddEdit( {}, {}, { second } ) );
    newer.Merge( pending );

    DRC_ONLINE_PROGRESS again;
    DRC_ONLINE_RESULT   result =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, newer, codes, again, nullptr );

    BOOST_CHECK( !result.m_isIncomplete );
    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), result );

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        for( const KIID& id : marker->GetRCItem()->GetIDs() )
            BOOST_CHECK( id != firstId );
    }

    BOOST_CHECK( engine().GetItemScope() == nullptr );
}


// Two commits in quick succession while a run is in flight (issue 386), the second deleting an item.  The run holds the
// board: the editor dispatches nothing while it runs, so the commits are noted (as ids) and the run is superseded from
// inside it, and the board changes only once the run has returned.  Between the run and its replacement of the markers
// something else deletes one of the markers the run means to replace: the run, which holds ids and no pointers into
// the board, leaves it alone.  The run done again covers both commits and names nothing deleted, and the engine,
// which the editor shares, keeps no progress reporter of a run that has ended.
BOOST_FIXTURE_TEST_CASE( TwoCommitsWhileARunIsInFlightIncludingADeletedItem, ONLINE_DRC_FIXTURE )
{
    load();

    DRC_ONLINE_PROGRESS progress;
    checkWholeBoard( progress );

    FOOTPRINT* first = mostViolatedFootprint();
    BOOST_REQUIRE( first );

    FOOTPRINT* second = nullptr;

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        if( footprint != first && !second )
            second = footprint;
    }

    BOOST_REQUIRE( second );

    // The deleted item: a track with a violation, so that markers name it
    PCB_TRACK* doomed = nullptr;

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        for( const KIID& id : marker->GetRCItem()->GetIDs() )
        {
            if( BOARD_ITEM* item = m_board->ResolveItem( id, true ); item && item->Type() == PCB_TRACE_T && !doomed )
                doomed = static_cast<PCB_TRACK*>( item );
        }
    }

    BOOST_REQUIRE( doomed );

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    // The first commit, and its run
    first->Move( VECTOR2I( pcbIUScale.mmToIU( 1.27 ), 0 ) );
    m_board->BuildConnectivity();
    m_board->IncrementTimeStamp();

    DRC_ONLINE_PENDING pending;
    BOOST_REQUIRE( pending.AddEdit( {}, {}, { first } ) );

    // While it runs, two commits in quick succession: as the editor notes them, by id, superseding the run
    DRC_ONLINE_PENDING  newer;
    DRC_ONLINE_PROGRESS inFlight;
    int                 refreshes = 0;
    size_t              markersDuringRun = 0;

    inFlight.SetRefreshHandler(
            [&]()
            {
                if( ++refreshes != 1 )
                    return;

                markersDuringRun = m_board->Markers().size();

                BOOST_CHECK( newer.AddEdit( {}, {}, { second } ) );
                BOOST_CHECK( newer.AddEdit( {}, { doomed }, {} ) );
                inFlight.RequestCancel();
            } );

    DRC_ONLINE_RESULT superseded =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, pending, codes, inFlight, nullptr );

    BOOST_REQUIRE_GT( refreshes, 0 );
    BOOST_CHECK( superseded.m_isIncomplete );
    BOOST_CHECK( !superseded.m_error );
    BOOST_CHECK_EQUAL( m_board->Markers().size(), markersDuringRun );
    BOOST_CHECK( engine().GetItemScope() == nullptr );
    BOOST_CHECK( !engine().IsCancelled() );

    // The commits land now that the run has returned: the second footprint moves and the track is deleted
    KIID doomedId = doomed->m_Uuid;

    second->Move( VECTOR2I( 0, pcbIUScale.mmToIU( 1.27 ) ) );
    m_board->Remove( doomed );
    delete doomed;
    doomed = nullptr;
    m_board->BuildConnectivity();
    m_board->IncrementTimeStamp();

    // And something else deletes one of the markers the superseded run is to replace, before it replaces them
    std::vector<PCB_MARKER*> stale =
            DRC_ONLINE_CHECK::MarkersStillOnBoard( m_board.get(), superseded.m_staleMarkerIds );
    BOOST_REQUIRE( !stale.empty() );

    m_board->Delete( stale.front() );
    size_t markersBefore = m_board->Markers().size();
    size_t staleLeft = stale.size() - 1;
    size_t found = superseded.m_newMarkers.size();

    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), superseded );
    BOOST_CHECK_EQUAL( m_board->Markers().size(), markersBefore - staleLeft + found );

    // The run done again, with everything the three commits named
    newer.Merge( pending );

    DRC_ONLINE_PROGRESS again;
    DRC_ONLINE_RESULT   result =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, newer, codes, again, nullptr );

    BOOST_CHECK( result.m_wasRun );
    BOOST_CHECK( !result.m_isIncomplete );
    DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), result );

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        for( const KIID& id : marker->GetRCItem()->GetIDs() )
            BOOST_CHECK_MESSAGE( id != doomedId, "a marker names the deleted track" );
    }

    BOOST_CHECK( engine().GetItemScope() == nullptr );
    BOOST_CHECK( !engine().IsCancelled() );
}


// What the run's refresh throws (the editor's repaint, say) cannot unwind a provider past its worker tasks: the run is
// cancelled instead, ends incomplete with the exception in its result, and leaves the engine with no reporter and no
// handler of a run that has ended.  The next run is whole.
BOOST_FIXTURE_TEST_CASE( AnExceptionInTheRefreshCancelsTheRunAndLeavesTheEngineClean, ONLINE_DRC_FIXTURE )
{
    load();

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    for( int throwAt : { 1, 2, 5 } )
    {
        DRC_ONLINE_PENDING everything;
        everything.AddWholeBoard();

        int refreshes = 0;

        {
            DRC_ONLINE_PROGRESS throwing;
            throwing.SetRefreshHandler(
                    [&]()
                    {
                        if( ++refreshes == throwAt )
                            throw std::runtime_error( "the refresh failed" );
                    } );

            DRC_ONLINE_RESULT stopped;

            BOOST_CHECK_NO_THROW( stopped = DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM,
                                                                       everything, codes, throwing, nullptr ) );

            if( refreshes >= throwAt )
            {
                BOOST_CHECK( stopped.m_isIncomplete );
                BOOST_CHECK( stopped.m_error );
                BOOST_CHECK( throwing.IsCancelled() );
            }

            DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), stopped );
        }

        // The progress is gone: the engine must not still be reading it
        BOOST_CHECK( !engine().IsCancelled() );
        BOOST_CHECK( engine().GetItemScope() == nullptr );
    }

    DRC_ONLINE_PROGRESS whole;
    DRC_ONLINE_RESULT   full = checkWholeBoard( whole );

    BOOST_CHECK( !full.m_isIncomplete );
    BOOST_CHECK( !full.m_error );
}

// The box the long run shows: DRC, the count and the Checking line, the same line the status bar carries.
BOOST_AUTO_TEST_CASE( TheRunBoxSaysViolationsAndWhatIsBeingChecked )
{
    DRC_RUN_BOX_STATE state;
    state.violations = 3;
    state.checking = wxS( "Clearance Constraint" );
    state.fraction = 0.4;

    std::vector<wxString> lines = BuildDrcRunBoxLines( state );

    BOOST_REQUIRE_EQUAL( lines.size(), 3u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "DRC" ) );
    BOOST_CHECK_EQUAL( lines[1], wxS( "Violations : 3" ) );
    BOOST_CHECK_EQUAL( lines[2], wxS( "Checking : Clearance Constraint" ) );
    BOOST_CHECK_EQUAL( BuildDrcCheckingLine( state.checking ), lines[2] );
}


// Cancel is drawn, not a window: the tool hit-tests a click with the box's own layout (decision 48)
BOOST_AUTO_TEST_CASE( TheRunBoxCancelIsWhereItIsDrawn )
{
    PCB_DRC_RUN_BOX box;
    const VECTOR2I  canvas( 1600, 800 );

    DRC_RUN_BOX_STATE state;
    state.checking = wxS( "Checking track & via clearances..." );
    state.fraction = 0.5;
    box.SetState( state );

    // The middle of Cancel: the panel is 56 characters wide, centered, and Cancel ends its last row
    const VECTOR2D cancel( 987.0, 71.0 );

    BOOST_CHECK( !box.IsOnCancel( cancel, canvas ) );

    box.SetShown( true );

    BOOST_CHECK( box.IsOnCancel( cancel, canvas ) );
    BOOST_CHECK( box.IsOnCancel( VECTOR2D( 1020.0, 80.0 ), canvas ) );  // up to the panel's corner
    BOOST_CHECK( !box.IsOnCancel( VECTOR2D( 800.0, 71.0 ), canvas ) );  // the bar
    BOOST_CHECK( !box.IsOnCancel( VECTOR2D( 987.0, 30.0 ), canvas ) );  // the text rows
    BOOST_CHECK( !box.IsOnCancel( VECTOR2D( 987.0, 120.0 ), canvas ) ); // the board below the box
    BOOST_CHECK( !box.IsOnCancel( VECTOR2D( 1040.0, 71.0 ), canvas ) ); // beside the box

    // On a narrower canvas the box, and Cancel with it, moves
    BOOST_CHECK( !box.IsOnCancel( cancel, VECTOR2I( 1000, 800 ) ) );
    BOOST_CHECK( box.IsOnCancel( VECTOR2D( 687.0, 71.0 ), VECTOR2I( 1000, 800 ) ) );
}


BOOST_AUTO_TEST_CASE( TheProgressReportsItsPhasesAndStopsWhenCancelled )
{
    DRC_ONLINE_PROGRESS progress;
    int                 refreshes = 0;

    progress.SetNumPhases( 4 );
    progress.SetRefreshHandler(
            [&]()
            {
                ++refreshes;
            } );

    BOOST_CHECK_EQUAL( progress.GetFraction(), 0.0 );

    progress.AdvancePhase( wxS( "Testing copper clearances" ) );
    progress.SetCurrentProgress( 0.5 );

    BOOST_CHECK_EQUAL( progress.GetPhaseText(), wxS( "Testing copper clearances" ) );
    BOOST_CHECK_CLOSE( progress.GetFraction(), 0.375, 0.001 );

    BOOST_CHECK( progress.KeepRefreshing() );
    BOOST_CHECK_EQUAL( refreshes, 1 );

    progress.RequestCancel();

    BOOST_CHECK( progress.IsCancelled() );
    BOOST_CHECK( !progress.KeepRefreshing() );
}


// A run over the whole board has no scope: the providers test every item as a batch run does, and the markers are
// the batch run's, whichever way the all-track-errors flag was.
BOOST_FIXTURE_TEST_CASE( AWholeBoardRunHasNoScopeAndEqualsABatchRun, ONLINE_DRC_FIXTURE )
{
    load();
    engine().SetViolationLimit( 10000000 );

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    // What a batch run reports of the on-line codes
    std::multiset<std::string> expected;

    engine().SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I&, int,
                 const std::function<void( PCB_MARKER* )>& )
            {
                if( !codes.contains( aItem->GetErrorCode() ) )
                    return;

                std::vector<std::string> ids;

                for( const KIID& id : aItem->GetIDs() )
                    ids.push_back( id.AsStdString() );

                std::sort( ids.begin(), ids.end() );

                std::string key = std::to_string( aItem->GetErrorCode() );

                for( const std::string& id : ids )
                    key += " " + id;

                expected.insert( key );
            } );

    engine().RunTests( EDA_UNITS::MM, false, false );
    engine().ClearViolationHandler();

    BOOST_REQUIRE( !expected.empty() );

    DRC_ONLINE_PENDING everything;
    everything.AddWholeBoard();

    bool                hadScope = false;
    DRC_ONLINE_PROGRESS progress;
    progress.SetRefreshHandler(
            [&]()
            {
                hadScope |= engine().GetItemScope() != nullptr;
            } );

    DRC_ONLINE_RESULT result =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, progress, nullptr );

    std::multiset<std::string> found;

    for( const std::unique_ptr<PCB_MARKER>& marker : result.m_newMarkers )
        found.insert( markerKey( marker.get() ) );

    BOOST_CHECK( !hadScope );
    BOOST_CHECK( !result.m_isIncomplete );
    BOOST_CHECK( found == expected );
    BOOST_TEST_MESSAGE( found.size() << " markers" );
}


// A pour that ignores on-line violations (the Polygon Pour Manager's "Ignore On-Line DRC Violations", #298) raises no
// marker in an on-line run, and every other marker is as before; a batch run still reports the pour's violations.
BOOST_FIXTURE_TEST_CASE( APourIgnoringOnLineViolationsRaisesNoOnLineMarker, ONLINE_DRC_FIXTURE )
{
    load();
    engine().SetViolationLimit( 10000000 );

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );
    DRC_ONLINE_PENDING      everything;
    everything.AddWholeBoard();

    auto keysOf = [&]( const DRC_ONLINE_RESULT& aResult )
    {
        std::multiset<std::string> keys;

        for( const std::unique_ptr<PCB_MARKER>& marker : aResult.m_newMarkers )
            keys.insert( markerKey( marker.get() ) );

        return keys;
    };

    DRC_ONLINE_PROGRESS before;
    DRC_ONLINE_RESULT   withPours =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, before, nullptr );
    std::multiset<std::string> allKeys = keysOf( withPours );

    // The pours some violation names: they are the ones to ignore
    std::set<std::string> pourIds;

    for( ZONE* zone : m_board->Zones() )
    {
        for( const std::string& key : allKeys )
        {
            if( key.find( zone->m_Uuid.AsStdString() ) != std::string::npos )
            {
                zone->SetIgnoringOnlineDrc( true );
                pourIds.insert( zone->m_Uuid.AsStdString() );
            }
        }
    }

    BOOST_REQUIRE_MESSAGE( !pourIds.empty(), "the crowded demo has violations naming a pour" );

    std::multiset<std::string> expected;

    for( const std::string& key : allKeys )
    {
        bool isAboutAnIgnoringPour = false;

        for( const std::string& id : pourIds )
            isAboutAnIgnoringPour |= key.find( id ) != std::string::npos;

        if( !isAboutAnIgnoringPour )
            expected.insert( key );
    }

    DRC_ONLINE_PROGRESS after;
    DRC_ONLINE_RESULT   ignoring =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, after, nullptr );

    BOOST_CHECK( keysOf( ignoring ) == expected );
    BOOST_CHECK_LT( expected.size(), allKeys.size() );

    // A batch run is not on-line: it still finds them
    size_t batchAboutPours = 0;

    engine().SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I&, int,
                 const std::function<void( PCB_MARKER* )>& )
            {
                for( const KIID& id : aItem->GetIDs() )
                {
                    if( pourIds.contains( id.AsStdString() ) )
                    {
                        ++batchAboutPours;
                        break;
                    }
                }
            } );

    engine().RunTests( EDA_UNITS::MM, false, false );
    engine().ClearViolationHandler();

    BOOST_CHECK_GT( batchAboutPours, 0u );
}


// A run is given back between its cache steps and in the loops of each, not only where a provider reports: a cancel
// at any call of the refresh handler stops the run, leaves the engine and the board's caches fit for the next, and the
// next run finds what a run that was never cancelled finds.
BOOST_FIXTURE_TEST_CASE( ARunCancelledAtAnyProgressCallLeavesTheNextRunWhole, ONLINE_DRC_FIXTURE )
{
    load();

    DRC_ONLINE_PENDING everything;
    everything.AddWholeBoard();

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );

    // The whole run, counting its progress calls
    int                 calls = 0;
    DRC_ONLINE_PROGRESS reference;
    reference.SetRefreshHandler(
            [&]()
            {
                ++calls;
            } );

    m_board->IncrementTimeStamp();

    DRC_ONLINE_RESULT whole =
            DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, reference, nullptr );

    std::multiset<std::string> expected;

    for( const std::unique_ptr<PCB_MARKER>& marker : whole.m_newMarkers )
        expected.insert( markerKey( marker.get() ) );

    // Seven are the steps every run takes, whatever the time: the cache steps' ends, then each provider's phase
    BOOST_REQUIRE_GE( calls, 7 );
    BOOST_TEST_MESSAGE( calls << " progress calls in a whole-board run" );

    std::vector<int> cancelAt = { 1, 2, 3, 4, 5, 6, 7 };
    int              cancelled = 0;

    for( int point : cancelAt )
    {
        int                 seen = 0;
        DRC_ONLINE_PROGRESS interrupted;
        interrupted.SetRefreshHandler(
                [&]()
                {
                    if( ++seen == point )
                        interrupted.RequestCancel();
                } );

        m_board->IncrementTimeStamp();

        DRC_ONLINE_RESULT partial = DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything,
                                                               codes, interrupted, nullptr );

        BOOST_CHECK_MESSAGE( partial.m_isIncomplete, "a cancel at call " << point << " did not stop the run" );
        BOOST_CHECK( engine().GetItemScope() == nullptr );
        cancelled += partial.m_isIncomplete ? 1 : 0;

        // The next run starts from what the cancelled one left: its trees and its kept holes, if it built them
        DRC_ONLINE_PROGRESS next;
        DRC_ONLINE_RESULT   again =
                DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, everything, codes, next, nullptr );

        std::multiset<std::string> found;

        for( const std::unique_ptr<PCB_MARKER>& marker : again.m_newMarkers )
            found.insert( markerKey( marker.get() ) );

        BOOST_CHECK_MESSAGE( found == expected, "the run after a cancel at call " << point << " found " << found.size()
                                                                                  << " markers, not "
                                                                                  << expected.size() );
    }

    BOOST_CHECK_EQUAL( cancelled, static_cast<int>( cancelAt.size() ) );
}


// A step that does not report on its own reports through the engine at most every DRC_PROGRESS_INTERVAL_MS, at once
// when asked, and says so when the run has been cancelled.
BOOST_FIXTURE_TEST_CASE( PulsesAreRateLimitedAndSeeACancel, ONLINE_DRC_FIXTURE )
{
    load();

    int                 calls = 0;
    DRC_ONLINE_PROGRESS progress;
    progress.SetRefreshHandler(
            [&]()
            {
                ++calls;
            } );

    engine().SetProgressReporter( &progress );

    BOOST_CHECK( engine().PulseProgress( true ) );
    BOOST_CHECK_EQUAL( calls, 1 );

    // Called in a loop that takes far less than the interval, it reports once at the most
    for( int ii = 0; ii < 1000; ++ii )
        BOOST_CHECK( engine().PulseProgress() );

    BOOST_CHECK_LE( calls, 2 );

    progress.RequestCancel();
    BOOST_CHECK( !engine().PulseProgress() );
    BOOST_CHECK( !engine().PulseProgress( true ) );

    engine().SetProgressReporter( nullptr );
    BOOST_CHECK( engine().PulseProgress() );
}


BOOST_AUTO_TEST_SUITE_END()
