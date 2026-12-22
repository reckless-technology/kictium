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
 * The router's rule resolver caches the clearance of a pair that includes an item the router built, such as the line
 * it is routing, by the items' properties. When a clearance rule reads geometry, those properties must hold all of the
 * item's geometry: two lines, arcs or vias of the same net, width and layer can need different clearances. These cases
 * pin that the cache never gives one such item the clearance of another, whatever order they are asked in, and that a
 * segment's clearance is evaluated at its own width, not at the width of the last line asked about.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <netinfo.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_arc.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_segment.h>
#include <router/pns_segment_constraint_cache.h>
#include <router/pns_via.h>
#include <zone.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <initializer_list>
#include <memory>


namespace
{

int mm( double aMillimetres )
{
    return pcbIUScale.mmToIU( aMillimetres );
}


/**
 * A track of net 2 along y = -40 mm, a rule area named "Slow" from (20, 20) to (30, 30) mm, and a rule giving 1 mm of
 * clearance to an item that intersects the area, where the default is 0.2 mm
 */
struct CLEARANCE_CACHE_FIXTURE
{
    explicit CLEARANCE_CACHE_FIXTURE( const wxString& aMoreRules = wxEmptyString, bool aHasAreaRule = true )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        settings.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );

        for( int netCode : { 1, 2 } )
        {
            NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, wxString::Format( wxS( "N%d" ), netCode ), netCode );
            m_board.Add( net );
            m_nets.push_back( net );
        }

        m_track = new PCB_TRACK( &m_board );
        m_track->SetLayer( F_Cu );
        m_track->SetStart( VECTOR2I( 0, mm( -40 ) ) );
        m_track->SetEnd( VECTOR2I( mm( 50 ), mm( -40 ) ) );
        m_track->SetWidth( mm( 0.2 ) );
        m_track->SetNet( m_nets[1] );
        m_board.Add( m_track );

        ZONE* area = new ZONE( &m_board );
        area->SetIsRuleArea( true );
        area->SetZoneName( wxS( "Slow" ) );
        area->SetLayerSet( LSET::AllCuMask() );

        for( const VECTOR2I& corner : { VECTOR2I( mm( 20 ), mm( 20 ) ), VECTOR2I( mm( 30 ), mm( 20 ) ),
                                        VECTOR2I( mm( 30 ), mm( 30 ) ), VECTOR2I( mm( 20 ), mm( 30 ) ) } )
        {
            area->AppendCorner( corner, -1 );
        }

        m_board.Add( area );

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_clearance_cache.kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) );

            if( aHasAreaRule )
            {
                file.Write( wxS( "(rule \"slow\" (constraint clearance (min 1mm))"
                                 " (condition \"A.intersectsArea('Slow')\"))\n" ) );
            }

            file.Write( aMoreRules );
        }

        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
        settings.m_DRCEngine->InitEngine( m_rulesFile );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    ~CLEARANCE_CACHE_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    /// A line of net 1 on F.Cu, @a aWidth wide, from (0, 0) to (50, 0) mm through @a aCorner
    PNS::LINE makeLine( const VECTOR2I& aCorner, int aWidth = mm( 0.2 ) )
    {
        PNS::LINE line;
        line.SetShape( SHAPE_LINE_CHAIN( { VECTOR2I( 0, 0 ), aCorner, VECTOR2I( mm( 50 ), 0 ) } ) );
        line.SetWidth( aWidth );
        line.SetLayer( m_iface.GetPNSLayerFromBoardLayer( F_Cu ) );
        line.SetNet( m_nets[0] );
        return line;
    }

    /// The clearance the router's world gives between @a aItem and the track
    int clearance( const PNS::ITEM& aItem )
    {
        PNS::NODE* world = m_router.GetWorld();
        PNS::ITEM* track = world->FindItemByParent( m_track );

        BOOST_REQUIRE( track );
        return world->GetRuleResolver()->Clearance( &aItem, track, false );
    }

    BOARD                      m_board;
    std::vector<NETINFO_ITEM*> m_nets;
    PCB_TRACK*                 m_track = nullptr;
    wxFileName                 m_rulesFile;
    PNS_KICAD_IFACE_BASE       m_iface;
    PNS::ROUTER                m_router;
};

/**
 * The same board, where the clearance of a hole follows one thing of it that a rule reads: 1.2 mm in the area, 0.8 mm
 * for a hole of 0.5 mm or more, 0.7 mm in a via of 1 mm or more; the last rule that fits wins
 */
struct HOLE_CLEARANCE_FIXTURE : public CLEARANCE_CACHE_FIXTURE
{
    HOLE_CLEARANCE_FIXTURE() :
            CLEARANCE_CACHE_FIXTURE( wxS(
                    "(rule \"wide via\" (constraint hole_clearance (min 0.7mm)) (condition \"A.Diameter >= 1mm\"))\n"
                    "(rule \"large hole\" (constraint hole_clearance (min 0.8mm)) (condition \"A.Hole >= 0.5mm\"))\n"
                    "(rule \"slow hole\" (constraint hole_clearance (min 1.2mm))"
                    " (condition \"A.intersectsArea('Slow')\"))\n" ) )
    {
    }

    /// With other rules, and no rule that reads the area
    explicit HOLE_CLEARANCE_FIXTURE( const wxString& aRules ) :
            CLEARANCE_CACHE_FIXTURE( aRules, false )
    {
    }

    PNS_LAYER_RANGE layers() const
    {
        return PNS_LAYER_RANGE( m_iface.GetPNSLayerFromBoardLayer( F_Cu ), m_iface.GetPNSLayerFromBoardLayer( B_Cu ) );
    }

    /// A via of net 1 the router made, which has no board item
    std::unique_ptr<PNS::VIA> makeVia( const VECTOR2I& aPosition, int aDiameter, int aDrill )
    {
        return std::make_unique<PNS::VIA>( aPosition, layers(), aDiameter, aDrill, m_nets[0] );
    }

    /// Check two holes' clearances, asked for in both orders
    void checkInBothOrders( const PNS::ITEM* aFirst, double aFirstMm, const PNS::ITEM* aSecond, double aSecondMm )
    {
        BOOST_CHECK_EQUAL( clearance( *aFirst ), mm( aFirstMm ) );
        BOOST_CHECK_EQUAL( clearance( *aSecond ), mm( aSecondMm ) );

        m_router.GetWorld()->GetRuleResolver()->ClearCaches();

        BOOST_CHECK_EQUAL( clearance( *aSecond ), mm( aSecondMm ) );
        BOOST_CHECK_EQUAL( clearance( *aFirst ), mm( aFirstMm ) );
    }
};

/// The rules read only the via's width, not an area, so the router remembers a hole's clearance by its properties
struct VIA_WIDTH_RULE_FIXTURE : public HOLE_CLEARANCE_FIXTURE
{
    VIA_WIDTH_RULE_FIXTURE() :
            HOLE_CLEARANCE_FIXTURE( wxS( "(rule \"wide via\" (constraint hole_clearance (min 0.7mm)) (condition "
                                         "\"A.Diameter >= 1mm\"))\n" ) )
    {
    }
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsClearanceCache, CLEARANCE_CACHE_FIXTURE )


/**
 * Two lines with the same ends, net, width and layer, one bent through the area and one bent away from it, each get
 * their own clearance whichever is asked first.
 */
BOOST_AUTO_TEST_CASE( LineClearanceDoesNotDependOnQueryOrder )
{
    PNS::LINE throughArea = makeLine( VECTOR2I( mm( 25 ), mm( 25 ) ) );
    PNS::LINE awayFromArea = makeLine( VECTOR2I( mm( 25 ), mm( -25 ) ) );

    BOOST_CHECK_EQUAL( clearance( throughArea ), mm( 1 ) );
    BOOST_CHECK_EQUAL( clearance( awayFromArea ), mm( 0.2 ) );

    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( awayFromArea ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearance( throughArea ), mm( 1 ) );
}


/**
 * A line that extends another by a segment outside the area gets its own clearance, though the segments the two share
 * were answered for the shorter line: a line's segments each get the rules' answer, and the smallest one wins.
 */
BOOST_AUTO_TEST_CASE( LineSharingSegmentsGetsItsOwnClearance )
{
    auto makeChain = [&]( std::initializer_list<VECTOR2I> aPoints )
    {
        PNS::LINE line;
        line.SetShape( SHAPE_LINE_CHAIN( aPoints ) );
        line.SetWidth( mm( 0.2 ) );
        line.SetLayer( m_iface.GetPNSLayerFromBoardLayer( F_Cu ) );
        line.SetNet( m_nets[0] );
        return line;
    };

    // Both segments of the shorter line cross the area; the longer line's last segment stays clear of it
    PNS::LINE shorter = makeChain(
            { VECTOR2I( mm( 22 ), mm( 22 ) ), VECTOR2I( mm( 28 ), mm( 22 ) ), VECTOR2I( mm( 40 ), mm( 22 ) ) } );
    PNS::LINE longer = makeChain( { VECTOR2I( mm( 22 ), mm( 22 ) ), VECTOR2I( mm( 28 ), mm( 22 ) ),
                                    VECTOR2I( mm( 40 ), mm( 22 ) ), VECTOR2I( mm( 40 ), mm( -10 ) ) } );

    BOOST_CHECK_EQUAL( clearance( shorter ), mm( 1 ) );
    BOOST_CHECK_EQUAL( clearance( longer ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearance( shorter ), mm( 1 ) );

    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( longer ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearance( shorter ), mm( 1 ) );
}


/**
 * A line clear of the area, asked about against a segment of another net that a shove moves out of the area, gets the
 * clearance for where the segment is now: the segment keeps its address, but the answers remembered for it held its
 * old place.
 */
BOOST_AUTO_TEST_CASE( LineAgainstMovedSegmentIsEvaluatedAfresh )
{
    PNS::LINE    line = makeLine( VECTOR2I( mm( 25 ), mm( -25 ) ) );
    PNS::SEGMENT other(
            SHAPE_SEGMENT( SEG( VECTOR2I( mm( 22 ), mm( 22 ) ), VECTOR2I( mm( 28 ), mm( 22 ) ) ), mm( 0.2 ) ),
            m_nets[1] );
    other.SetLayer( m_iface.GetPNSLayerFromBoardLayer( F_Cu ) );

    PNS::RULE_RESOLVER* resolver = m_router.GetWorld()->GetRuleResolver();

    BOOST_CHECK_EQUAL( resolver->Clearance( &line, &other, false ), mm( 1 ) );

    other.SetEnds( VECTOR2I( mm( 22 ), mm( -30 ) ), VECTOR2I( mm( 28 ), mm( -30 ) ) );

    BOOST_CHECK_EQUAL( resolver->Clearance( &line, &other, false ), mm( 0.2 ) );
}


/**
 * A segment 0.2 mm wide whose edge passes 0.4 mm from the area gets the default clearance, also after a line wide
 * enough to reach the area at the segment's place was asked about.
 */
BOOST_AUTO_TEST_CASE( SegmentClearanceUsesItsOwnWidth )
{
    PNS::SEGMENT segment(
            SHAPE_SEGMENT( SEG( VECTOR2I( mm( 10 ), mm( 19.5 ) ), VECTOR2I( mm( 40 ), mm( 19.5 ) ) ), mm( 0.2 ) ),
            m_nets[0] );
    segment.SetLayer( m_iface.GetPNSLayerFromBoardLayer( F_Cu ) );

    BOOST_CHECK_EQUAL( clearance( segment ), mm( 0.2 ) );

    clearance( makeLine( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 2 ) ) );
    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( segment ), mm( 0.2 ) );
}


/**
 * Two arcs with the same ends, net, width and layer, one bulging into the area and one bulging away from it, each get
 * their own clearance whichever is asked first.
 */
BOOST_AUTO_TEST_CASE( ArcClearanceDoesNotDependOnQueryOrder )
{
    const int layer = m_iface.GetPNSLayerFromBoardLayer( F_Cu );
    auto      makeArc = [&]( const VECTOR2I& aMid )
    {
        PNS::ARC arc( SHAPE_ARC( VECTOR2I( mm( 10 ), mm( 22 ) ), aMid, VECTOR2I( mm( 40 ), mm( 22 ) ), mm( 0.2 ) ),
                      m_nets[0] );
        arc.SetLayer( layer );
        return arc;
    };

    PNS::ARC intoArea = makeArc( VECTOR2I( mm( 25 ), mm( 25 ) ) );
    PNS::ARC awayFromArea = makeArc( VECTOR2I( mm( 25 ), mm( 10 ) ) );

    BOOST_CHECK_EQUAL( clearance( intoArea ), mm( 1 ) );
    BOOST_CHECK_EQUAL( clearance( awayFromArea ), mm( 0.2 ) );

    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( awayFromArea ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearance( intoArea ), mm( 1 ) );
}


/**
 * Two vias of the same net and size, one in the area and one outside it, each get their own clearance whichever is
 * asked first.
 */
BOOST_AUTO_TEST_CASE( ViaClearanceDoesNotDependOnQueryOrder )
{
    const PNS_LAYER_RANGE layers( m_iface.GetPNSLayerFromBoardLayer( F_Cu ),
                                  m_iface.GetPNSLayerFromBoardLayer( B_Cu ) );

    PNS::VIA inArea( VECTOR2I( mm( 25 ), mm( 25 ) ), layers, mm( 0.6 ), mm( 0.3 ), m_nets[0] );
    PNS::VIA outsideArea( VECTOR2I( mm( 25 ), mm( -25 ) ), layers, mm( 0.6 ), mm( 0.3 ), m_nets[0] );

    BOOST_CHECK_EQUAL( clearance( inArea ), mm( 1 ) );
    BOOST_CHECK_EQUAL( clearance( outsideArea ), mm( 0.2 ) );

    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( outsideArea ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearance( inArea ), mm( 1 ) );
}


BOOST_AUTO_TEST_SUITE_END()


/**
 * The rules see a hole the router made where it is, with its own size and the width of the via it is in (#717).
 */
BOOST_FIXTURE_TEST_SUITE( PnsHoleClearance, HOLE_CLEARANCE_FIXTURE )


BOOST_AUTO_TEST_CASE( AHoleIsSeenWhereItIs )
{
    std::unique_ptr<PNS::VIA> inArea = makeVia( VECTOR2I( mm( 25 ), mm( 25 ) ), mm( 0.6 ), mm( 0.3 ) );
    std::unique_ptr<PNS::VIA> outsideArea = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 0.6 ), mm( 0.3 ) );
    const int                 elsewhere = clearance( *outsideArea->Hole() );

    BOOST_CHECK_LT( elsewhere, mm( 0.7 ) );
    checkInBothOrders( inArea->Hole(), 1.2, outsideArea->Hole(), pcbIUScale.IUTomm( elsewhere ) );
}


BOOST_AUTO_TEST_CASE( AHoleIsSeenWithItsOwnSize )
{
    std::unique_ptr<PNS::VIA> small = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 1 ), mm( 0.3 ) );
    std::unique_ptr<PNS::VIA> large = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 1 ), mm( 0.5 ) );

    checkInBothOrders( small->Hole(), 0.7, large->Hole(), 0.8 );
}


BOOST_AUTO_TEST_CASE( AHoleIsSeenInItsOwnVia )
{
    std::unique_ptr<PNS::VIA> narrow = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 0.6 ), mm( 0.3 ) );
    std::unique_ptr<PNS::VIA> wide = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 1 ), mm( 0.3 ) );
    const int                 inNarrow = clearance( *narrow->Hole() );

    BOOST_CHECK_LT( inNarrow, mm( 0.7 ) );
    checkInBothOrders( wide->Hole(), 0.7, narrow->Hole(), pcbIUScale.IUTomm( inNarrow ) );
}


/// The same where the clearance is remembered: two holes alike but for their vias do not share it
BOOST_FIXTURE_TEST_CASE( AHolesClearanceIsRememberedWithItsViasWidth, VIA_WIDTH_RULE_FIXTURE )
{
    std::unique_ptr<PNS::VIA> narrow = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 0.6 ), mm( 0.3 ) );
    std::unique_ptr<PNS::VIA> wide = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 1 ), mm( 0.3 ) );
    const int                 inNarrow = clearance( *narrow->Hole() );

    BOOST_CHECK_LT( inNarrow, mm( 0.7 ) );
    checkInBothOrders( wide->Hole(), 0.7, narrow->Hole(), pcbIUScale.IUTomm( inNarrow ) );
}


/// A hole in no via is as wide as it is drilled, whatever via was asked about before it
BOOST_AUTO_TEST_CASE( AHoleInNoViaHasItsOwnWidth )
{
    std::unique_ptr<PNS::VIA>  wide = makeVia( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 1 ), mm( 0.3 ) );
    std::unique_ptr<PNS::HOLE> alone(
            PNS::HOLE::MakeCircularHole( VECTOR2I( mm( 25 ), mm( -25 ) ), mm( 0.15 ), layers() ) );
    alone->SetNet( m_nets[0] );

    BOOST_CHECK_EQUAL( clearance( *wide->Hole() ), mm( 0.7 ) );
    BOOST_CHECK_LT( clearance( *alone ), mm( 0.7 ) );
}


BOOST_AUTO_TEST_SUITE_END()


/**
 * The segment cache keeps a rule's answer by context and end points in a flat array that grows to a set capacity and
 * empties itself when it is three quarters full at that capacity. These cases pin that it finds what it was given and
 * nothing else, keeps answers apart when only their rule differs, survives its own growth, and stays within its bound.
 */
BOOST_AUTO_TEST_SUITE( PnsSegmentConstraintCache )


DRC_CONSTRAINT clearanceConstraint( int aMin, DRC_RULE* aRule )
{
    DRC_CONSTRAINT constraint( CLEARANCE_CONSTRAINT );
    constraint.Value().SetMin( aMin );
    constraint.SetParentRule( aRule );
    return constraint;
}


VECTOR2I point( int aIndex )
{
    return VECTOR2I( aIndex * 1000, aIndex * 7 );
}


BOOST_AUTO_TEST_CASE( FindsOnlyWhatItWasGiven )
{
    DRC_RULE                      rule( wxT( "rule" ) );
    PNS::SEGMENT_CONSTRAINT_CACHE cache( 1024 );

    BOOST_CHECK( !cache.Find( 1, point( 0 ), point( 1 ) ) );

    cache.Insert( 1, point( 0 ), point( 1 ), clearanceConstraint( 5, &rule ) );

    const DRC_CONSTRAINT* found = cache.Find( 1, point( 0 ), point( 1 ) );
    BOOST_REQUIRE( found );
    BOOST_CHECK_EQUAL( found->GetValue().Min(), 5 );

    // Another context, the end points the other way round, or another end point is another segment
    BOOST_CHECK( !cache.Find( 2, point( 0 ), point( 1 ) ) );
    BOOST_CHECK( !cache.Find( 1, point( 1 ), point( 0 ) ) );
    BOOST_CHECK( !cache.Find( 1, point( 0 ), point( 2 ) ) );
}


BOOST_AUTO_TEST_CASE( KeepsAnswersOfDifferentRulesApart )
{
    DRC_RULE                      first( wxT( "first" ) );
    DRC_RULE                      second( wxT( "second" ) );
    PNS::SEGMENT_CONSTRAINT_CACHE cache( 1024 );

    // The same value from two rules: the router reports the rule's name, so the answers must not be merged
    cache.Insert( 1, point( 0 ), point( 1 ), clearanceConstraint( 5, &first ) );
    cache.Insert( 1, point( 1 ), point( 2 ), clearanceConstraint( 5, &second ) );
    cache.Insert( 1, point( 2 ), point( 3 ), clearanceConstraint( 6, &first ) );

    BOOST_REQUIRE( cache.Find( 1, point( 0 ), point( 1 ) ) );
    BOOST_REQUIRE( cache.Find( 1, point( 1 ), point( 2 ) ) );
    BOOST_REQUIRE( cache.Find( 1, point( 2 ), point( 3 ) ) );
    BOOST_CHECK( cache.Find( 1, point( 0 ), point( 1 ) )->GetParentRule() == &first );
    BOOST_CHECK( cache.Find( 1, point( 1 ), point( 2 ) )->GetParentRule() == &second );
    BOOST_CHECK_EQUAL( cache.Find( 1, point( 2 ), point( 3 ) )->GetValue().Min(), 6 );
}


BOOST_AUTO_TEST_CASE( FindsEverythingAfterGrowing )
{
    DRC_RULE                      rule( wxT( "rule" ) );
    PNS::SEGMENT_CONSTRAINT_CACHE cache( 1 << 16 );
    const int                     count = 40000;

    for( int i = 0; i < count; i++ )
        cache.Insert( static_cast<uint32_t>( i % 7 ), point( i ), point( i + 1 ), clearanceConstraint( i % 3, &rule ) );

    BOOST_CHECK_EQUAL( cache.Size(), static_cast<size_t>( count ) );
    BOOST_CHECK_EQUAL( cache.Capacity(), static_cast<size_t>( 1 << 16 ) );

    for( int i = 0; i < count; i++ )
    {
        const DRC_CONSTRAINT* found = cache.Find( static_cast<uint32_t>( i % 7 ), point( i ), point( i + 1 ) );
        BOOST_REQUIRE( found );
        BOOST_CHECK_EQUAL( found->GetValue().Min(), i % 3 );
    }
}


BOOST_AUTO_TEST_CASE( EmptiesItselfAtItsBound )
{
    DRC_RULE                      rule( wxT( "rule" ) );
    PNS::SEGMENT_CONSTRAINT_CACHE cache( 1024 );
    const int                     bound = static_cast<int>( cache.MaxSize() );

    BOOST_CHECK_EQUAL( bound, 768 );

    for( int i = 0; i < bound; i++ )
        cache.Insert( 1, point( i ), point( i + 1 ), clearanceConstraint( 1, &rule ) );

    BOOST_CHECK_EQUAL( cache.Size(), static_cast<size_t>( bound ) );
    BOOST_CHECK( cache.Find( 1, point( 0 ), point( 1 ) ) );

    // One more than the bound starts again from empty, and the new entry is kept
    cache.Insert( 1, point( bound ), point( bound + 1 ), clearanceConstraint( 2, &rule ) );

    BOOST_CHECK_EQUAL( cache.Size(), static_cast<size_t>( 1 ) );
    BOOST_CHECK_EQUAL( cache.Capacity(), static_cast<size_t>( 1024 ) );
    BOOST_CHECK( !cache.Find( 1, point( 0 ), point( 1 ) ) );
    BOOST_REQUIRE( cache.Find( 1, point( bound ), point( bound + 1 ) ) );
    BOOST_CHECK_EQUAL( cache.Find( 1, point( bound ), point( bound + 1 ) )->GetValue().Min(), 2 );
}


BOOST_AUTO_TEST_CASE( TheCapacityIsAPowerOfTwoAndNotTooSmall )
{
    // The array starts at 1024 entries and doubles, so any other bound would be passed, or never met
    for( size_t capacity : std::initializer_list<size_t>{ 1024, 2048, 1 << 23 } )
        BOOST_CHECK_NO_THROW( PNS::SEGMENT_CONSTRAINT_CACHE cache( capacity ) );

    for( size_t capacity : std::initializer_list<size_t>{ 0, 1, 512, 1023, 1025, 1536 } )
    {
        BOOST_TEST_CONTEXT( "capacity " << capacity )
        {
            CHECK_WX_ASSERT( PNS::SEGMENT_CONSTRAINT_CACHE cache( capacity ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( ClearKeepsRoomAndReleaseGivesItBack )
{
    DRC_RULE                      rule( wxT( "rule" ) );
    PNS::SEGMENT_CONSTRAINT_CACHE cache( 1 << 12 );

    for( int i = 0; i < 2000; i++ )
        cache.Insert( 1, point( i ), point( i + 1 ), clearanceConstraint( 1, &rule ) );

    const size_t capacity = cache.Capacity();

    cache.Clear();
    BOOST_CHECK_EQUAL( cache.Size(), static_cast<size_t>( 0 ) );
    BOOST_CHECK_EQUAL( cache.Capacity(), capacity );
    BOOST_CHECK( !cache.Find( 1, point( 0 ), point( 1 ) ) );

    cache.Release();
    BOOST_CHECK_EQUAL( cache.Capacity(), static_cast<size_t>( 0 ) );
    BOOST_CHECK( !cache.Find( 1, point( 0 ), point( 1 ) ) );

    cache.Insert( 1, point( 0 ), point( 1 ), clearanceConstraint( 3, &rule ) );
    BOOST_REQUIRE( cache.Find( 1, point( 0 ), point( 1 ) ) );
    BOOST_CHECK_EQUAL( cache.Find( 1, point( 0 ), point( 1 ) )->GetValue().Min(), 3 );
}


BOOST_AUTO_TEST_SUITE_END()
