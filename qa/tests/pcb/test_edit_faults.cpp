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

// Faults which ended the program or never let a zone fill or a rule check finish (#1173).

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <chrono>
#include <memory>
#include <stdexcept>
#include <thread>

#include <wx/log.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <geometry/shape_poly_set.h>
#include <netinfo.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <progress_reporter.h>
#include <zone.h>
#include <zone_filler.h>


namespace
{

/**
 * Fails a fill which makes no progress for too long, so that a fill which never finishes is a failed test and not a
 * stopped suite; and optionally throws from a fill task, which reports its progress here.
 */
class DEADLINE_REPORTER : public PROGRESS_REPORTER
{
public:
    explicit DEADLINE_REPORTER( bool aThrowFromTasks = false ) :
            m_throwFromTasks( aThrowFromTasks ),
            m_deadline( std::chrono::steady_clock::now() + std::chrono::seconds( 20 ) )
    {
    }

    void SetNumPhases( int ) override {}
    void AddPhases( int ) override {}
    void BeginPhase( int ) override {}
    void AdvancePhase() override {}
    void AdvancePhase( const wxString& ) override {}
    void Report( const wxString& ) override {}
    void SetCurrentProgress( double ) override {}
    void SetMaxProgress( int ) override {}
    void SetTitle( const wxString& ) override {}
    bool IsCancelled() const override { return false; }

    void AdvanceProgress() override
    {
        // The fill also reports progress from its own thread, between the tasks
        if( m_throwFromTasks && std::this_thread::get_id() != m_testThread )
            throw std::runtime_error( "a fill task failed" );
    }

    bool KeepRefreshing( bool ) override
    {
        if( std::chrono::steady_clock::now() > m_deadline )
            throw std::runtime_error( "the fill did not finish" );

        return true;
    }

private:
    bool                                  m_throwFromTasks;
    std::thread::id                       m_testThread = std::this_thread::get_id();
    std::chrono::steady_clock::time_point m_deadline;
};


ZONE* addSquareZone( BOARD& aBoard, const wxString& aNetName, int aLeftMm )
{
    NETINFO_ITEM* net = aBoard.FindNet( aNetName );

    if( !net )
    {
        net = new NETINFO_ITEM( &aBoard, aNetName );
        aBoard.Add( net );
    }

    ZONE* zone = new ZONE( &aBoard );
    zone->SetLayer( F_Cu );
    zone->SetNet( net );
    zone->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );

    const VECTOR2I origin( pcbIUScale.mmToIU( aLeftMm ), 0 );
    const int      side = pcbIUScale.mmToIU( 20 );

    zone->AppendCorner( origin, -1 );
    zone->AppendCorner( origin + VECTOR2I( side, 0 ), -1 );
    zone->AppendCorner( origin + VECTOR2I( side, side ), -1 );
    zone->AppendCorner( origin + VECTOR2I( 0, side ), -1 );

    aBoard.Add( zone );
    return zone;
}

} // namespace


BOOST_AUTO_TEST_SUITE( EditFaults )


// Old boards give their zones one identifier, which left two overlapping zones of one priority waiting on each other
BOOST_AUTO_TEST_CASE( ZonesWithOneIdentifierFinishFilling )
{
    BOARD board;
    ZONE* first = addSquareZone( board, wxS( "first" ), 0 );
    ZONE* second = addSquareZone( board, wxS( "second" ), 10 );

    const_cast<KIID&>( second->m_Uuid ) = first->m_Uuid;

    DEADLINE_REPORTER reporter;
    ZONE_FILLER       filler( &board, nullptr );
    filler.SetProgressReporter( &reporter );

    BOOST_CHECK( filler.Fill( board.Zones() ) );
    BOOST_CHECK( first->IsFilled() );
    BOOST_CHECK( second->IsFilled() );
}


// With one identifier, neither of two zones of one priority outranked the other, so both poured over the overlap
BOOST_AUTO_TEST_CASE( ZonesWithOneIdentifierDoNotShortTheirNets )
{
    BOARD board;
    ZONE* first = addSquareZone( board, wxS( "first" ), 0 );
    ZONE* second = addSquareZone( board, wxS( "second" ), 10 );

    const_cast<KIID&>( second->m_Uuid ) = first->m_Uuid;

    BOOST_CHECK( first->HigherPriority( second ) != second->HigherPriority( first ) );

    DEADLINE_REPORTER reporter;
    ZONE_FILLER       filler( &board, nullptr );
    filler.SetProgressReporter( &reporter );
    BOOST_REQUIRE( filler.Fill( board.Zones() ) );

    SHAPE_POLY_SET overlap = *first->GetFilledPolysList( F_Cu );
    overlap.BooleanIntersection( *second->GetFilledPolysList( F_Cu ) );
    BOOST_CHECK_EQUAL( overlap.OutlineCount(), 0 );
}


// The pool swallowed what a fill task threw, and Fill() then waited for that task for good
BOOST_AUTO_TEST_CASE( AFillTaskWhichThrowsFailsTheFill )
{
    BOARD board;
    addSquareZone( board, wxS( "first" ), 0 );

    wxLogNull         silence;
    DEADLINE_REPORTER reporter( true );
    ZONE_FILLER       filler( &board, nullptr );
    filler.SetProgressReporter( &reporter );

    bool didFill = true;
    BOOST_CHECK_NO_THROW( didFill = filler.Fill( board.Zones() ) );
    BOOST_CHECK( !didFill );
}


// An outline which touches the first one at its first corner took that corner out of the ring the bridge search walks
BOOST_AUTO_TEST_CASE( BridgeSearchOfTouchingOutlinesEnds, *boost::unit_test::timeout( 20 ) )
{
    const int      side = pcbIUScale.mmToIU( 10 );
    SHAPE_POLY_SET polys;

    polys.NewOutline();
    polys.Append( 0, 0 );
    polys.Append( side, 0 );
    polys.Append( side, side );
    polys.Append( 0, side );

    polys.NewOutline();
    polys.Append( -side, 0 );
    polys.Append( -side, -side );
    polys.Append( 0, -side );
    polys.Append( 0, 0 );

    BOARD       board;
    ZONE_FILLER filler( &board, nullptr );
    filler.connect_nearby_polys( polys, pcbIUScale.mmToIU( 1 ) );

    BOOST_CHECK_EQUAL( polys.OutlineCount(), 2 );
}


// The check engine kept the rule of a keepout which had been deleted, and looked at the zone for the next via
BOOST_AUTO_TEST_CASE( RulesOfADeletedKeepoutLeaveItAlone )
{
    BOARD board;
    ZONE* keepout = addSquareZone( board, wxS( "none" ), 0 );
    keepout->SetIsRuleArea( true );
    keepout->SetDoNotAllowVias( true );

    DRC_ENGINE engine( &board, &board.GetDesignSettings() );
    engine.InitEngine( wxFileName() );

    PCB_VIA* via = new PCB_VIA( &board );
    via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 5 ) ) );
    board.Add( via );

    BOOST_CHECK( !engine.EvalRules( DISALLOW_CONSTRAINT, via, nullptr, F_Cu ).IsNull() );

    board.Remove( keepout );
    delete keepout;

    BOOST_CHECK( engine.EvalRules( DISALLOW_CONSTRAINT, via, nullptr, F_Cu ).IsNull() );
}


// A deleted marker waits on the undo list, where a new compile of the rules cannot reach its pointer to a rule
BOOST_AUTO_TEST_CASE( ADeletedMarkerKeepsItsRuleThroughARecompile )
{
    BOARD board;
    ZONE* keepout = addSquareZone( board, wxS( "none" ), 0 );
    keepout->SetIsRuleArea( true );
    keepout->SetDoNotAllowVias( true );

    DRC_ENGINE engine( &board, &board.GetDesignSettings() );
    engine.InitEngine( wxFileName() );
    BOOST_REQUIRE( !engine.GetRules().empty() );

    DRC_RULE*      rule = engine.GetRules().back().get();
    const wxString name = rule->m_Name;

    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_ALLOWED_ITEMS );
    item->SetViolatingRule( rule );

    PCB_MARKER* marker = new PCB_MARKER( item, VECTOR2I( 0, 0 ), F_Cu );
    board.Add( marker );
    board.Remove( marker );

    engine.InitEngine( wxFileName() );

    BOOST_REQUIRE( item->GetViolatingRule() );
    BOOST_CHECK_EQUAL( item->GetViolatingRule()->m_Name, name );

    delete marker;
}


BOOST_AUTO_TEST_SUITE_END()
