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
 * @file test_pns_shove_arc.cpp
 *
 * A track which the shove pushes does not end inside the clearance of another net's arc (#1127): the arc is shoved
 * out of its way, or the move is refused.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <router/pns_arc.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <memory>
#include <set>
#include <vector>


namespace
{
VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( pcbIUScale.mmToIU( aX ), pcbIUScale.mmToIU( aY ) );
}


constexpr double TRACK_WIDTH_MM = 0.25;
constexpr double CLEARANCE_MM = 0.2;


/**
 * Three nets, each from pad to pad.  The middle segment of net A's track, along y = 18, is dragged down.  Net B's
 * straight track along y = 19 is in its way, and below that the top of net C's track, an arc, reaches y = 20.
 */
struct SHOVE_INTO_ARC_FIXTURE
{
    SHOVE_INTO_ARC_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( CLEARANCE_MM ) );

        // A name of its own, so that two runs of the suite at once do not share the file
        const wxString reserved = wxFileName::CreateTempFileName( wxS( "kictium-1127-" ) );
        m_rulesFile = wxFileName( reserved );
        m_rulesFile.SetExt( wxS( "kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            BOOST_REQUIRE( file.IsOpened() );
            file.Write( wxS( "(version 1)\n" ) );
        }

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( m_rulesFile );
        wxRemoveFile( reserved );

        for( int code = 1; code <= 3; code++ )
        {
            m_nets.push_back( new NETINFO_ITEM( &m_board, wxString::Format( wxS( "N%d" ), code ), code ) );
            m_board.Add( m_nets.back() );
        }

        for( const VECTOR2I& position : { at( 12, 14 ), at( 28, 14 ) } )
            addPad( position, m_nets[0] );

        addTrack( at( 12, 14 ), at( 16, 18 ), m_nets[0] );
        m_dragged = addTrack( at( 16, 18 ), at( 24, 18 ), m_nets[0] );
        addTrack( at( 24, 18 ), at( 28, 14 ), m_nets[0] );

        for( const VECTOR2I& position : { at( 8, 19 ), at( 32, 19 ) } )
            addPad( position, m_nets[1] );

        addTrack( at( 8, 19 ), at( 32, 19 ), m_nets[1] );

        for( const VECTOR2I& position : { at( 12, 24 ), at( 28, 24 ) } )
            addPad( position, m_nets[2] );

        addTrack( at( 12, 24 ), at( 18, 21 ), m_nets[2] );

        PCB_ARC* arc = new PCB_ARC( &m_board );
        arc->SetMid( at( 20, 20 ) );
        place( arc, at( 18, 21 ), at( 22, 21 ), m_nets[2] );

        addTrack( at( 22, 21 ), at( 28, 24 ), m_nets[2] );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_settings.SetMode( PNS::RM_Shove );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    ~SHOVE_INTO_ARC_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    void addPad( const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
        pad->SetSize( F_Cu, at( 0.6, 0.6 ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
    }

    void place( PCB_TRACK* aTrack, const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        aTrack->SetStart( aStart );
        aTrack->SetEnd( aEnd );
        aTrack->SetWidth( pcbIUScale.mmToIU( TRACK_WIDTH_MM ) );
        aTrack->SetLayer( F_Cu );
        aTrack->SetNet( aNet );
        m_board.Add( aTrack );
    }

    PCB_TRACK* addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* track = new PCB_TRACK( &m_board );
        place( track, aStart, aEnd, aNet );
        return track;
    }

    /// Drags net A's middle segment down to a height and puts it there; false if the router refused
    bool dragTo( double aY )
    {
        PNS::ITEM* segment = m_router.GetWorld()->FindItemByParent( m_dragged );
        BOOST_REQUIRE( segment );

        PNS::ITEM_SET items;
        items.Add( segment );
        BOOST_REQUIRE( m_router.StartDragging( at( 20, 18 ), items, PNS::DM_ANY ) );

        bool moved = m_router.Move( at( 20, aY ), nullptr );

        if( moved )
            moved = m_router.FixRoute( at( 20, aY ), nullptr, false, false );

        m_router.StopRouting();
        return moved;
    }

    /// Tracks of different nets closer than the clearance, in the router's world
    int violations() const
    {
        std::vector<std::vector<PNS::ITEM*>> items;

        for( NETINFO_ITEM* net : m_nets )
        {
            std::set<PNS::ITEM*> found;
            m_router.GetWorld()->AllItemsInNet( net, found, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
            items.emplace_back( found.begin(), found.end() );
        }

        // The hulls are polygons, so a push may leave a few nanometers less than the clearance
        const int required = pcbIUScale.mmToIU( CLEARANCE_MM ) - 100;
        int       count = 0;

        for( size_t first = 0; first < items.size(); first++ )
        {
            for( size_t second = first + 1; second < items.size(); second++ )
            {
                for( const PNS::ITEM* a : items[first] )
                {
                    for( const PNS::ITEM* b : items[second] )
                    {
                        if( a->Shape( 0 )->Collide( b->Shape( 0 ), required ) )
                            count++;
                    }
                }
            }
        }

        return count;
    }

    BOARD                      m_board;
    std::vector<NETINFO_ITEM*> m_nets;
    PCB_TRACK*                 m_dragged = nullptr;
    wxFileName                 m_rulesFile;
    PNS_KICAD_IFACE_BASE       m_iface;
    PNS::ROUTING_SETTINGS      m_settings;
    PNS::ROUTER                m_router;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PNSShoveArc )


BOOST_AUTO_TEST_CASE( APushedTrackDoesNotEndInsideAnArcsClearance )
{
    for( double y : { 18.4, 18.8, 19.2, 19.4, 19.6, 19.8, 20.2, 20.6 } )
    {
        BOOST_TEST_CONTEXT( "dragged to y = " << y )
        {
            SHOVE_INTO_ARC_FIXTURE fixture;
            BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

            BOOST_CHECK( fixture.dragTo( y ) );
            BOOST_CHECK_EQUAL( fixture.violations(), 0 );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
