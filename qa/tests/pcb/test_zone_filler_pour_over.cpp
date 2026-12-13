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
 * @file test_zone_filler_pour_over.cpp
 *
 * What a polygon pour pours over of its own net (Altium's pour-over choice, #298). With All Same Net Objects, KiCad's
 * own fill, a pour covers its net's tracks and runs up to a higher-priority pour of its net. With Same Net Polygons
 * Only it keeps the clearance from its net's tracks, and its net's vias still connect. With Don't Pour Over Same Net
 * Objects it also keeps the clearance from a higher-priority pour of its net. The fills are made on a board built here,
 * with the threaded filler, and must come out the same on every run.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <advanced_config.h>
#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <netinfo.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <zone.h>

#include <filesystem>
#include <memory>
#include <vector>


namespace
{

int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// A 20 mm square board with one net, GND; its pours keep 0.2 mm clearance
struct POUR_OVER_BOARD
{
    std::unique_ptr<BOARD> m_board = std::make_unique<BOARD>();
    NETINFO_ITEM*          m_gnd = nullptr;

    POUR_OVER_BOARD()
    {
        PCB_SHAPE* edge = new PCB_SHAPE( m_board.get(), SHAPE_T::RECTANGLE );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( VECTOR2I( 0, 0 ) );
        edge->SetEnd( VECTOR2I( mm( 20 ), mm( 20 ) ) );
        m_board->Add( edge );

        m_gnd = new NETINFO_ITEM( m_board.get(), wxS( "GND" ), 1 );
        m_board->Add( m_gnd );

        BOARD_DESIGN_SETTINGS& settings = m_board->GetDesignSettings();
        auto                   engine = std::make_shared<DRC_ENGINE>( m_board.get(), &settings );
        engine->InitEngine( wxFileName() );
        settings.m_DRCEngine = engine;
    }

    ZONE* addPour( double aLeft, double aTop, double aRight, double aBottom, unsigned aPriority )
    {
        ZONE* zone = new ZONE( m_board.get() );
        zone->SetLayer( F_Cu );
        zone->SetNet( m_gnd );
        zone->SetAssignedPriority( aPriority );
        zone->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );
        zone->SetLocalClearance( mm( 0.2 ) ); // a new zone's own is 0.5 mm
        zone->AppendCorner( VECTOR2I( mm( aLeft ), mm( aTop ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( aRight ), mm( aTop ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( aRight ), mm( aBottom ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( aLeft ), mm( aBottom ) ), -1 );
        m_board->Add( zone );
        return zone;
    }

    void fill()
    {
        for( ZONE* zone : m_board->Zones() )
            zone->UnFill();

        m_board->BuildConnectivity();
        KI_TEST::FillZones( m_board.get() );
    }
};


bool isPoured( const ZONE* aZone, double aX, double aY )
{
    std::shared_ptr<SHAPE_POLY_SET> fill = aZone->GetFilledPolysList( F_Cu );

    return fill && fill->Contains( VECTOR2I( mm( aX ), mm( aY ) ) );
}


/// Restores the iterative refill setting a test changed
struct ITERATIVE_REFILL_GUARD
{
    ADVANCED_CFG& m_config = const_cast<ADVANCED_CFG&>( ADVANCED_CFG::GetCfg() );
    bool          m_original = m_config.m_ZoneFillIterativeRefill;

    ~ITERATIVE_REFILL_GUARD() { m_config.m_ZoneFillIterativeRefill = m_original; }
};

} // namespace


BOOST_AUTO_TEST_SUITE( ZoneFillPourOver )


// A GND track 0.25 mm wide runs across a GND pour at y = 10 mm, and a GND via sits at (10, 5). Over all objects the
// pour covers the track; otherwise it keeps 0.2 mm from the track's edge, at 0.325 mm from its middle. The via
// connects in every case.
BOOST_AUTO_TEST_CASE( SameNetTracksArePouredOverOrKeptClearOf )
{
    for( POUR_OVER pourOver :
         { POUR_OVER::ALL_SAME_NET_OBJECTS, POUR_OVER::SAME_NET_POURS_ONLY, POUR_OVER::NO_SAME_NET_OBJECTS } )
    {
        POUR_OVER_BOARD board;
        ZONE*           pour = board.addPour( 2, 2, 18, 18, 0 );
        pour->SetPourOver( pourOver );

        PCB_TRACK* track = new PCB_TRACK( board.m_board.get() );
        track->SetLayer( F_Cu );
        track->SetNet( board.m_gnd );
        track->SetWidth( mm( 0.25 ) );
        track->SetStart( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        track->SetEnd( VECTOR2I( mm( 15 ), mm( 10 ) ) );
        board.m_board->Add( track );

        PCB_VIA* via = new PCB_VIA( board.m_board.get() );
        via->SetNet( board.m_gnd );
        via->SetPosition( VECTOR2I( mm( 10 ), mm( 5 ) ) );
        via->SetWidth( PADSTACK::ALL_LAYERS, mm( 0.6 ) );
        via->SetDrill( mm( 0.3 ) );
        via->SetLayerPair( F_Cu, B_Cu );
        board.m_board->Add( via );

        board.fill();

        const bool isOverAll = pourOver == POUR_OVER::ALL_SAME_NET_OBJECTS;
        BOOST_TEST_CONTEXT( "pour over " << static_cast<int>( pourOver ) )
        {
            BOOST_CHECK_EQUAL( isPoured( pour, 10, 10 ), isOverAll );
            BOOST_CHECK_EQUAL( isPoured( pour, 10, 10.25 ), isOverAll );
            BOOST_CHECK( isPoured( pour, 10, 10.45 ) );

            // the via's ring is joined to the pour all round
            BOOST_CHECK( isPoured( pour, 10, 5.32 ) );
            BOOST_CHECK( isPoured( pour, 10.32, 5 ) );
        }
    }
}


// Two GND pours overlap: the higher-priority one from x = 2 to 10 mm, the lower from 6 to 18 mm. The lower is cut back
// to the higher's outline and meets it there, unless it pours over nothing of its net, when it keeps 0.2 mm from it.
// Each way is filled five times, with and without the iterative refill, and comes out the same every time.
BOOST_AUTO_TEST_CASE( AHigherSameNetPourIsMetOrKeptClearOfAndTheFillIsTheSameEveryTime )
{
    ITERATIVE_REFILL_GUARD guard;

    for( bool isIterative : { true, false } )
    {
        guard.m_config.m_ZoneFillIterativeRefill = isIterative;

        for( POUR_OVER pourOver :
             { POUR_OVER::ALL_SAME_NET_OBJECTS, POUR_OVER::SAME_NET_POURS_ONLY, POUR_OVER::NO_SAME_NET_OBJECTS } )
        {
            POUR_OVER_BOARD board;
            ZONE*           higher = board.addPour( 2, 2, 10, 18, 2 );
            ZONE*           lower = board.addPour( 6, 4, 18, 16, 1 );
            lower->SetPourOver( pourOver );

            BOOST_TEST_CONTEXT( "iterative " << isIterative << ", pour over " << static_cast<int>( pourOver ) )
            {
                board.fill();

                const bool isClear = pourOver == POUR_OVER::NO_SAME_NET_OBJECTS;

                BOOST_CHECK( isPoured( higher, 9.9, 10 ) );
                BOOST_CHECK( !isPoured( lower, 9.9, 10 ) );
                BOOST_CHECK_EQUAL( isPoured( lower, 10.1, 10 ), !isClear );
                BOOST_CHECK( isPoured( lower, 10.3, 10 ) );

                const HASH_128 higherFill = higher->GetFilledPolysList( F_Cu )->GetHash();
                const HASH_128 lowerFill = lower->GetFilledPolysList( F_Cu )->GetHash();

                for( int run = 0; run < 4; ++run )
                {
                    board.fill();

                    BOOST_CHECK( higher->GetFilledPolysList( F_Cu )->GetHash() == higherFill );
                    BOOST_CHECK( lower->GetFilledPolysList( F_Cu )->GetHash() == lowerFill );
                }
            }
        }
    }
}


// The choice is saved in the board file as a custom property that every KiCad version keeps, and only when it is not
// KiCad's own: a pour over all its net's objects carries none.
BOOST_AUTO_TEST_CASE( TheChoiceIsSavedInTheBoardFile )
{
    POUR_OVER_BOARD board;
    ZONE*           overAll = board.addPour( 2, 2, 8, 8, 0 );
    ZONE*           poursOnly = board.addPour( 10, 2, 18, 8, 0 );
    ZONE*           nothing = board.addPour( 2, 10, 8, 18, 0 );

    poursOnly->SetPourOver( POUR_OVER::SAME_NET_POURS_ONLY );
    nothing->SetPourOver( POUR_OVER::NO_SAME_NET_OBJECTS );

    wxString value;
    BOOST_CHECK( !overAll->GetCustomProperty( wxS( "kictium_pour_over" ), value ) );

    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_pour_over";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );
    const std::filesystem::path boardPath = directory / "pour_over.kicad_pcb";

    KI_TEST::DumpBoardToFile( *board.m_board, boardPath );
    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );
    BOOST_REQUIRE( reloaded );

    for( ZONE* zone : reloaded->Zones() )
    {
        if( zone->m_Uuid == overAll->m_Uuid )
            BOOST_CHECK( zone->GetPourOver() == POUR_OVER::ALL_SAME_NET_OBJECTS );
        else if( zone->m_Uuid == poursOnly->m_Uuid )
            BOOST_CHECK( zone->GetPourOver() == POUR_OVER::SAME_NET_POURS_ONLY );
        else
            BOOST_CHECK( zone->GetPourOver() == POUR_OVER::NO_SAME_NET_OBJECTS );
    }

    std::filesystem::remove_all( directory );
}


BOOST_AUTO_TEST_SUITE_END()
