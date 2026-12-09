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
 * After a change to the design rules alone, the router's tools keep their world and take the new rules with
 * PNS_KICAD_IFACE_BASE::SyncRules() (#491). These cases pin that the world then answers with the new clearance at once,
 * as a full SyncWorld() would, and that its items are the same ones.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <netinfo.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <memory>


namespace
{

int mm( double aMillimetres )
{
    return pcbIUScale.mmToIU( aMillimetres );
}


/// Two tracks of different nets, 10 mm apart, and a rules file the test rewrites
struct SYNC_RULES_FIXTURE
{
    SYNC_RULES_FIXTURE()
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

            PCB_TRACK* track = new PCB_TRACK( &m_board );
            track->SetLayer( F_Cu );
            track->SetStart( VECTOR2I( 0, mm( 10 ) * ( netCode - 1 ) ) );
            track->SetEnd( VECTOR2I( mm( 5 ), mm( 10 ) * ( netCode - 1 ) ) );
            track->SetWidth( mm( 0.2 ) );
            track->SetNet( net );
            m_board.Add( track );
            m_tracks.push_back( track );
        }

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_sync_rules.kicad_dru" ) );
        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
    }

    ~SYNC_RULES_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    /// Write a rule giving every pair of items @a aClearanceMm and compile it, as the rules editor's OK does
    void setClearanceRule( double aClearanceMm )
    {
        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxString::Format( wxS( "(version 1)\n(rule \"all\" (constraint clearance (min %gmm)))\n" ),
                                          aClearanceMm ) );
        }

        m_board.GetDesignSettings().m_DRCEngine->InitEngine( m_rulesFile );
    }

    /// The clearance the router's world gives between the two tracks
    int worldClearance( PNS::ROUTER& aRouter )
    {
        PNS::NODE* world = aRouter.GetWorld();
        PNS::ITEM* first = world->FindItemByParent( m_tracks[0] );
        PNS::ITEM* second = world->FindItemByParent( m_tracks[1] );

        BOOST_REQUIRE( first && second );
        return world->GetRuleResolver()->Clearance( first, second, false );
    }

    BOARD                   m_board;
    std::vector<PCB_TRACK*> m_tracks;
    wxFileName              m_rulesFile;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsSyncRules, SYNC_RULES_FIXTURE )


BOOST_AUTO_TEST_CASE( NewClearanceHoldsAtOnce )
{
    setClearanceRule( 0.3 );

    PNS_KICAD_IFACE_BASE iface;
    PNS::ROUTER          router;
    iface.SetBoard( &m_board );
    router.SetInterface( &iface );
    router.ClearWorld();
    router.SyncWorld();

    BOOST_CHECK_EQUAL( worldClearance( router ), mm( 0.3 ) );

    PNS::NODE* world = router.GetWorld();
    PNS::ITEM* firstBefore = world->FindItemByParent( m_tracks[0] );

    // The rules editor's OK: a new rule, compiled, and the world given the rules alone
    setClearanceRule( 1.5 );
    iface.SyncRules( world );

    BOOST_CHECK_EQUAL( worldClearance( router ), mm( 1.5 ) );

    // The world is the one it was, with the same items, and it looks far enough for the new clearance
    BOOST_CHECK( router.GetWorld() == world );
    BOOST_CHECK( world->FindItemByParent( m_tracks[0] ) == firstBefore );
    BOOST_CHECK_GE( world->GetMaxClearance(), mm( 1.5 ) );
}


BOOST_AUTO_TEST_CASE( SameAnswerAsAFullSync )
{
    setClearanceRule( 0.3 );

    PNS_KICAD_IFACE_BASE kept;
    PNS::ROUTER          keptRouter;
    kept.SetBoard( &m_board );
    keptRouter.SetInterface( &kept );
    keptRouter.ClearWorld();
    keptRouter.SyncWorld();

    setClearanceRule( 0.8 );
    kept.SyncRules( keptRouter.GetWorld() );

    PNS_KICAD_IFACE_BASE fresh;
    PNS::ROUTER          freshRouter;
    fresh.SetBoard( &m_board );
    freshRouter.SetInterface( &fresh );
    freshRouter.ClearWorld();
    freshRouter.SyncWorld();

    BOOST_CHECK_EQUAL( worldClearance( keptRouter ), worldClearance( freshRouter ) );
    BOOST_CHECK_EQUAL( keptRouter.GetWorld()->GetMaxClearance(), freshRouter.GetWorld()->GetMaxClearance() );
}


BOOST_AUTO_TEST_SUITE_END()
