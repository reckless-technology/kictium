/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.TXT for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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
 * @file test_bus_migration_precondition.cpp
 *
 * The migrate-buses prompt in SCH_EDIT_FRAME::OpenProjectFiles() is gated on SCHEMATIC::GetBusesNeedingMigration(),
 * which reads the connectivity the program builds.  It once read the old connection graph, which the program no longer
 * fills, so the prompt never appeared (#1246).  The dialog itself is covered by the UI case ui_bus_migration.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <schematic.h>
#include <sch_bus_entry.h>
#include <sch_sheet_pin.h>
#include <sch_connection.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <settings/settings_manager.h>


BOOST_AUTO_TEST_SUITE( BusMigrationPrecondition )


struct BUS_MIGRATION_FIXTURE
{
    BUS_MIGRATION_FIXTURE()
    {
        m_mgr.LoadProject( "" );
        m_schematic = std::make_unique<SCHEMATIC>( &m_mgr.Prj() );
        m_schematic->Reset();
        SCH_SHEET* defaultSheet = m_schematic->GetTopLevelSheet( 0 );

        m_screen = new SCH_SCREEN( m_schematic.get() );
        m_sheet = new SCH_SHEET( m_schematic.get() );
        m_sheet->SetScreen( m_screen );
        m_schematic->AddTopLevelSheet( m_sheet );
        m_schematic->RemoveTopLevelSheet( defaultSheet );
        delete defaultSheet;
    }

    SETTINGS_MANAGER           m_mgr;
    std::unique_ptr<SCHEMATIC> m_schematic;
    SCH_SCREEN*                m_screen;
    SCH_SHEET*                 m_sheet;
};


BOOST_FIXTURE_TEST_CASE( BusWithTwoNamesIsReported, BUS_MIGRATION_FIXTURE )
{
    auto addBus = [&]( int aY, const wxString& aFirst, const wxString& aSecond )
    {
        // In two segments, so that the names are found across a joint
        for( int x : { 0, 2540000 } )
        {
            SCH_LINE* wire = new SCH_LINE( VECTOR2I( x, aY ), LAYER_BUS );
            wire->SetEndPoint( VECTOR2I( x + 2540000, aY ) );
            m_screen->Append( wire );
        }

        m_screen->Append( new SCH_LABEL( VECTOR2I( 0, aY ), aFirst ) );
        m_screen->Append( new SCH_LABEL( VECTOR2I( 5080000, aY ), aSecond ) );
    };

    // Only the first asks for a choice: one name twice does not, nor do two buses with a name each
    addBus( 0, wxT( "DATA[0..3]" ), wxT( "ADDR[0..3]" ) );
    addBus( 2540000, wxT( "SAME[0..3]" ), wxT( "SAME[0..3]" ) );
    m_screen->Append( new SCH_LABEL( VECTOR2I( 0, 5080000 ), wxT( "ALONE[0..3]" ) ) );
    m_screen->Append( new SCH_LABEL( VECTOR2I( 0, 7620000 ), wxT( "OTHER[0..3]" ) ) );

    m_schematic->RebuildConnectivity();

    // The editor asks after its load cleanup has taken merged wires out of the screen, so the connections are older
    // than the sheet
    m_screen->Append( new SCH_LINE( VECTOR2I( 0, 10160000 ), LAYER_WIRE ) );

    const std::vector<BUS_LABEL_CONFLICT> conflicts = m_schematic->GetBusesNeedingMigration();

    BOOST_REQUIRE_EQUAL( conflicts.size(), 1 );
    BOOST_REQUIRE_EQUAL( conflicts[0].labels.size(), 2 );
    BOOST_CHECK_EQUAL( conflicts[0].labels[0]->GetText(), wxString( wxT( "DATA[0..3]" ) ) );
    BOOST_CHECK_EQUAL( conflicts[0].labels[1]->GetText(), wxString( wxT( "ADDR[0..3]" ) ) );
}


// A wire with a bus entry at each end carries a member between two buses, which stay two buses
BOOST_FIXTURE_TEST_CASE( BusesJoinedByEntriesAreNotOne, BUS_MIGRATION_FIXTURE )
{
    constexpr int entry = 25400;
    constexpr int apart = 508000;

    // With a sheet pin between the two entries, and without
    for( bool hasSheetPin : { false, true } )
    {
        BOOST_TEST_CONTEXT( "sheet pin between: " << hasSheetPin )
        {
            m_screen->Clear();

            for( const auto& [y, name] : { std::pair( 0, wxT( "D[0..3]" ) ), std::pair( apart, wxT( "E[0..3]" ) ) } )
            {
                SCH_LINE* bus = new SCH_LINE( VECTOR2I( 0, y ), LAYER_BUS );
                bus->SetEndPoint( VECTOR2I( 254000, y ) );
                m_screen->Append( bus );
                m_screen->Append( new SCH_LABEL( VECTOR2I( 0, y ), name ) );
            }

            for( const auto& [y, height] : { std::pair( 0, entry ), std::pair( apart, -entry ) } )
            {
                SCH_BUS_WIRE_ENTRY* busEntry = new SCH_BUS_WIRE_ENTRY( VECTOR2I( 127000, y ) );
                busEntry->SetSize( VECTOR2I( entry, height ) );
                m_screen->Append( busEntry );
            }

            const VECTOR2I top( 127000 + entry, entry );
            const VECTOR2I middle( 127000 + entry, apart / 2 );
            const VECTOR2I bottom( 127000 + entry, apart - entry );

            for( const auto& [start, end] : { std::pair( top, middle ), std::pair( middle, bottom ) } )
            {
                SCH_LINE* wire = new SCH_LINE( start, LAYER_WIRE );
                wire->SetEndPoint( end );
                m_screen->Append( wire );
            }

            if( hasSheetPin )
            {
                SCH_SHEET* child = new SCH_SHEET( m_sheet, middle, VECTOR2I( 254000, 127000 ) );
                child->SetScreen( new SCH_SCREEN( m_schematic.get() ) );
                child->SetFileName( wxS( "child.kicad_sch" ) );
                SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( child, middle, wxT( "D0" ) );
                pin->SetSide( SHEET_SIDE::LEFT );
                child->AddPin( pin );
                m_screen->Append( child );
            }

            m_schematic->RefreshHierarchy();

            BOOST_CHECK_EQUAL( m_schematic->GetBusesNeedingMigration().size(), 0 );
        }
    }
}


// The dialog proposes a name covering every conflicting bus from these, and a narrower one would drop members
BOOST_FIXTURE_TEST_CASE( BusLabelGivesItsRange, BUS_MIGRATION_FIXTURE )
{
    SCH_CONNECTION connection( m_schematic->ConnectionGraph() );

    connection.ConfigureFromLabel( wxT( "D2[0..7]" ) );
    BOOST_CHECK_EQUAL( connection.VectorStart(), 0 );
    BOOST_CHECK_EQUAL( connection.VectorEnd(), 7 );

    connection.ConfigureFromLabel( wxT( "~{CS[15..8]}" ) );
    BOOST_CHECK_EQUAL( connection.VectorStart(), 8 );
    BOOST_CHECK_EQUAL( connection.VectorEnd(), 15 );
}


BOOST_AUTO_TEST_SUITE_END()
