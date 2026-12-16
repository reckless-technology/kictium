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
#include <footprint.h>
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
#include <router/pns_via.h>
#include <zone.h>

#include <wx/ffile.h>
#include <wx/filename.h>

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
    CLEARANCE_CACHE_FIXTURE()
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
        m_area = area;

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_clearance_cache.kicad_dru" ) );
        setRules( wxS( "(rule \"slow\" (constraint clearance (min 1mm)) (condition \"A.intersectsArea('Slow')\"))" ) );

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

    /// Replace the board's rules with @a aRules, and clear what the router remembers of the old ones
    void setRules( const wxString& aRules )
    {
        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) + aRules + wxS( "\n" ) );
        }

        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();
        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
        settings.m_DRCEngine->InitEngine( m_rulesFile );

        if( m_router.GetWorld() )
            m_router.GetWorld()->GetRuleResolver()->ClearCaches();
    }

    /// A line of net 1 on F.Cu, 0.2 mm wide, through @a aPoints
    PNS::LINE makeChain( std::initializer_list<VECTOR2I> aPoints )
    {
        PNS::LINE line;
        line.SetShape( SHAPE_LINE_CHAIN( aPoints ) );
        line.SetWidth( mm( 0.2 ) );
        line.SetLayer( m_iface.GetPNSLayerFromBoardLayer( F_Cu ) );
        line.SetNet( m_nets[0] );
        return line;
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
    ZONE*                      m_area = nullptr;
    wxFileName                 m_rulesFile;
    PNS_KICAD_IFACE_BASE       m_iface;
    PNS::ROUTER                m_router;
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
 * With a rule that lowers the clearance in the area, a line whose only segment in the area is its last gets the lower
 * clearance: the segments clear of the area share one answer, and the last one is evaluated on its own.
 */
BOOST_AUTO_TEST_CASE( LineWithOnlyItsLastSegmentInTheAreaGetsTheAreaClearance )
{
    setRules( wxS( "(rule \"fast\" (constraint clearance (min 0.1mm)) (condition \"A.intersectsArea('Slow')\"))" ) );

    PNS::LINE clear =
            makeChain( { VECTOR2I( 0, mm( -10 ) ), VECTOR2I( mm( 10 ), mm( -10 ) ), VECTOR2I( mm( 10 ), mm( 10 ) ) } );
    PNS::LINE entering = makeChain( { VECTOR2I( 0, mm( -10 ) ), VECTOR2I( mm( 10 ), mm( -10 ) ),
                                      VECTOR2I( mm( 10 ), mm( 10 ) ), VECTOR2I( mm( 25 ), mm( 25 ) ) } );

    BOOST_CHECK_EQUAL( clearance( clear ), mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearance( entering ), mm( 0.1 ) );
}


/**
 * When the area moves over a line that was clear of it, the line gets the area's clearance: the extent of the places
 * the rules can tell apart is built again once the board changes.
 */
BOOST_AUTO_TEST_CASE( ClearanceRuleExtentFollowsAMovedArea )
{
    setRules( wxS( "(rule \"fast\" (constraint clearance (min 0.1mm)) (condition \"A.intersectsArea('Slow')\"))" ) );

    PNS::LINE line = makeLine( VECTOR2I( mm( 25 ), mm( -25 ) ) );

    BOOST_CHECK_EQUAL( clearance( line ), mm( 0.2 ) );

    m_area->Move( VECTOR2I( 0, mm( -45 ) ) );
    m_board.IncrementTimeStamp();
    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( line ), mm( 0.1 ) );
}


/**
 * An area a footprint owns bounds the extent like a board's own, and moves with the footprint.
 */
BOOST_AUTO_TEST_CASE( ClearanceRuleExtentHoldsAFootprintsArea )
{
    FOOTPRINT* footprint = new FOOTPRINT( &m_board );
    ZONE*      owned = new ZONE( footprint );
    owned->SetIsRuleArea( true );
    owned->SetZoneName( wxS( "Owned" ) );
    owned->SetLayerSet( LSET::AllCuMask() );

    for( const VECTOR2I& corner : { VECTOR2I( mm( 35 ), mm( 20 ) ), VECTOR2I( mm( 45 ), mm( 20 ) ),
                                    VECTOR2I( mm( 45 ), mm( 30 ) ), VECTOR2I( mm( 35 ), mm( 30 ) ) } )
    {
        owned->AppendCorner( corner, -1 );
    }

    footprint->Add( owned );
    m_board.Add( footprint );
    m_board.IncrementTimeStamp();

    setRules( wxS( "(rule \"fast\" (constraint clearance (min 0.1mm)) (condition \"A.intersectsArea('Owned')\"))" ) );

    PNS::LINE inside = makeChain(
            { VECTOR2I( mm( 37 ), mm( 22 ) ), VECTOR2I( mm( 43 ), mm( 22 ) ), VECTOR2I( mm( 43 ), mm( 28 ) ) } );

    BOOST_CHECK_EQUAL( clearance( inside ), mm( 0.1 ) );

    footprint->Move( VECTOR2I( 0, mm( 20 ) ) );
    m_board.IncrementTimeStamp();
    m_router.GetWorld()->GetRuleResolver()->ClearCaches();

    BOOST_CHECK_EQUAL( clearance( inside ), mm( 0.2 ) );
}


/**
 * An area name that is a wildcard matches every area, so the extent holds them all rather than none.
 */
BOOST_AUTO_TEST_CASE( ClearanceRuleExtentHoldsEveryAreaAWildcardMatches )
{
    setRules( wxS( "(rule \"fast\" (constraint clearance (min 0.1mm)) (condition \"A.intersectsArea('*')\"))" ) );

    PNS::LINE inside = makeChain(
            { VECTOR2I( mm( 22 ), mm( 22 ) ), VECTOR2I( mm( 28 ), mm( 22 ) ), VECTOR2I( mm( 28 ), mm( 28 ) ) } );

    BOOST_CHECK_EQUAL( clearance( inside ), mm( 0.1 ) );
    BOOST_CHECK( m_board.GetDesignSettings().m_DRCEngine->ClearanceRuleExtent().has_value() );
}


/**
 * Which rules bound the extent. A negated area test is still one answer outside the area, so it keeps the extent; a
 * measured property, a courtyard function, or an area named by "A" or "B" gives none.
 */
BOOST_AUTO_TEST_CASE( ClearanceRuleExtentOnlyForConstantAreaTests )
{
    auto extentFor = [&]( const wxString& aCondition )
    {
        setRules( wxS( "(rule \"r\" (constraint clearance (min 0.1mm)) (condition \"" ) + aCondition + wxS( "\"))" ) );
        return m_board.GetDesignSettings().m_DRCEngine->ClearanceRuleExtent();
    };

    std::optional<std::vector<BOX2I>> negated = extentFor( wxS( "!A.intersectsArea('Slow')" ) );

    BOOST_REQUIRE( negated.has_value() );
    BOOST_CHECK_EQUAL( negated->size(), 1u );
    BOOST_CHECK( negated->front().Contains( VECTOR2I( mm( 25 ), mm( 25 ) ) ) );

    BOOST_CHECK( !extentFor( wxS( "A.Width > 0.1mm" ) ).has_value() );
    BOOST_CHECK( !extentFor( wxS( "A.intersectsCourtyard('U1')" ) ).has_value() );
    BOOST_CHECK( !extentFor( wxS( "A.intersectsArea('B')" ) ).has_value() );

    // The negated rule lowers the clearance of a line clear of the area
    setRules( wxS( "(rule \"r\" (constraint clearance (min 0.1mm)) (condition \"!A.intersectsArea('Slow')\"))" ) );
    BOOST_CHECK_EQUAL( clearance( makeLine( VECTOR2I( mm( 25 ), mm( -25 ) ) ) ), mm( 0.1 ) );
}


BOOST_AUTO_TEST_SUITE_END()
