/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>
#include <board.h>
#include <board_design_settings.h>
#include <eda_pattern_match.h>
#include <project/net_settings.h>
#include <board_connected_item.h>
#include <footprint.h>
#include <pad.h>
#include <import_net_names.h>
#include <import_net_reconciler.h>
#include <netlist_reader/pcb_netlist.h>
#include <netinfo.h>
#include <pcb_field.h>
#include <reporter.h>
#include <settings/settings_manager.h>
#include <set>
#include <tuple>

struct IMPORT_NET_NAMES_FIXTURE
{
    IMPORT_NET_NAMES_FIXTURE()
    {
        KI_TEST::LoadBoard( settings, "issue11814", board );
        BOOST_REQUIRE( board );
    }

    SETTINGS_MANAGER       settings;
    std::unique_ptr<BOARD> board;
};

BOOST_FIXTURE_TEST_SUITE( ImportedNetNames, IMPORT_NET_NAMES_FIXTURE )

BOOST_AUTO_TEST_CASE( RenamePreservesConnectedItemsAndBothNetIndexes )
{
    const wxString original = wxS( "Net-(Q6-Pad2)" );
    const wxString renamed = wxS( "Net-(Q6-B)" );
    NETINFO_ITEM*  net = board->FindNet( original );
    BOOST_REQUIRE( net );
    const int      code = net->GetNetCode();
    const unsigned netCount = board->GetNetInfo().GetNetCount();
    std::vector<std::tuple<BOARD_CONNECTED_ITEM*, NETINFO_ITEM*, int, wxString>> before;
    std::set<KICAD_T>                                                            renamedTypes;

    for( BOARD_CONNECTED_ITEM* item : board->AllConnectedItems() )
    {
        before.emplace_back( item, item->GetNet(), item->GetNetCode(), item->GetNetname() );

        if( item->GetNet() == net )
            renamedTypes.insert( item->Type() );
    }

    BOOST_REQUIRE( renamedTypes.count( PCB_PAD_T ) );
    BOOST_REQUIRE( renamedTypes.count( PCB_TRACE_T ) );
    BOOST_REQUIRE( renamedTypes.count( PCB_ZONE_T ) );
    WX_STRING_REPORTER reporter;
    BOOST_REQUIRE( ApplyImportedNetNameMap(
            *board, { { original, renamed }, { wxS( "N999999999" ), wxS( "Net-(Absent-Pad1)" ) } }, reporter ) );
    BOOST_CHECK( board->FindNet( original ) == nullptr );
    BOOST_CHECK( board->FindNet( renamed ) == net );
    BOOST_CHECK( board->FindNet( code ) == net );
    BOOST_CHECK_EQUAL( board->GetNetInfo().GetNetCount(), netCount );
    BOOST_CHECK( board->FindNet( wxS( "Net-(Absent-Pad1)" ) ) == nullptr );

    for( const auto& [item, oldNet, oldCode, oldName] : before )
    {
        BOOST_CHECK( item->GetNet() == oldNet );
        BOOST_CHECK_EQUAL( item->GetNetCode(), oldCode );
        BOOST_CHECK_EQUAL( item->GetNetname(), oldNet == net ? renamed : oldName );
    }
}

BOOST_AUTO_TEST_CASE( FootprintFieldsAreFilledNotOverwritten )
{
    FOOTPRINT* empty = board->FindFootprintByReference( wxS( "Q6" ) );
    FOOTPRINT* held = board->FindFootprintByReference( wxS( "Q3" ) );
    BOOST_REQUIRE( empty && held );

    empty->SetValue( wxString() );
    empty->GetField( wxS( "Description" ) )->SetText( wxString() );
    held->SetValue( wxS( "KeepMe" ) );

    NETLIST netlist;

    for( const wxString& ref : { wxS( "Q6" ), wxS( "Q3" ) } )
    {
        COMPONENT* component = new COMPONENT( LIB_ID(), ref, wxS( "FromSchematic" ), KIID_PATH(), {} );
        nlohmann::ordered_map<wxString, wxString> fields = { { wxS( "Reference" ), ref },
                                                             { wxS( "Value" ), wxS( "FromSchematic" ) },
                                                             { wxS( "Maker" ), wxS( "Acme" ) },
                                                             { wxS( "Description" ), wxS( "Resistor" ) } };

        if( ref == wxS( "Q6" ) )
            fields[wxS( "Serial" )] = wxString();

        component->SetFields( fields );
        netlist.AddComponent( component );
    }

    PCB_FIELD* maker = new PCB_FIELD( held, FIELD_T::USER );
    held->Add( maker );
    maker->SetName( wxS( "Maker" ) );
    maker->SetText( wxS( "Board" ) );
    held->GetField( wxS( "Description" ) )->SetText( wxS( "Mine" ) );

    BOOST_CHECK_EQUAL( FillImportedFootprintFields( *board, netlist ), 1 );
    BOOST_CHECK_EQUAL( empty->GetValue(), wxS( "FromSchematic" ) );
    BOOST_CHECK_EQUAL( empty->GetField( wxS( "Maker" ) )->GetText(), wxS( "Acme" ) );
    BOOST_CHECK_EQUAL( empty->GetField( wxS( "Description" ) )->GetText(), wxS( "Resistor" ) );
    BOOST_CHECK( empty->HasField( wxS( "Serial" ) ) );
    BOOST_CHECK_EQUAL( held->GetValue(), wxS( "KeepMe" ) );
    BOOST_CHECK_EQUAL( held->GetField( wxS( "Maker" ) )->GetText(), wxS( "Board" ) );
    BOOST_CHECK_EQUAL( held->GetField( wxS( "Description" ) )->GetText(), wxS( "Mine" ) );
}

BOOST_AUTO_TEST_CASE( ReferencesTakeTheSchematicSpelling )
{
    FOOTPRINT* lowered = board->FindFootprintByReference( wxS( "Q6" ) );
    FOOTPRINT* named = board->FindFootprintByReference( wxS( "Q3" ) );
    BOOST_REQUIRE( lowered && named );

    lowered->SetReference( wxS( "q6" ) );
    named->SetReference( wxS( "UNKQ3" ) );

    NETLIST netlist;

    for( const wxString& ref : { wxS( "Q6" ), wxS( "Q3" ) } )
        netlist.AddComponent( new COMPONENT( LIB_ID(), ref, wxS( "V" ), KIID_PATH(), {} ) );

    // UNK prefixes only a reference that starts with a non-letter, so UNKQ3 is its own reference
    BOOST_CHECK_EQUAL( ReconcileImportedReferences( *board, netlist ), 1 );
    BOOST_CHECK_EQUAL( lowered->GetReference(), wxS( "Q6" ) );
    BOOST_CHECK_EQUAL( named->GetReference(), wxS( "UNKQ3" ) );
}

// What names a net besides the board, such as the imported rules, must follow the renaming, so it is reported
BOOST_AUTO_TEST_CASE( ReconcileReportsTheRenamesItMade )
{
    const wxString original = wxS( "Net-(Q6-Pad2)" );
    const wxString renamed = wxS( "Net-(Q6-B)" );

    NETLIST                        netlist;
    std::map<wxString, COMPONENT*> components;

    // the schematic names each net as the board does, except the one it calls by its transistor's pin
    for( FOOTPRINT* footprint : board->Footprints() )
    {
        COMPONENT* component = new COMPONENT( LIB_ID(), footprint->GetReference(), wxS( "V" ), KIID_PATH(), {} );
        netlist.AddComponent( component );
        components[footprint->GetReference()] = component;

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() <= 0 )
                continue;

            component->AddNet( pad->GetNumber(), pad->GetNetname() == original ? renamed : pad->GetNetname(),
                               wxEmptyString, wxEmptyString );
        }
    }

    WX_STRING_REPORTER   reporter;
    NET_RECONCILE_RESULT result = ReconcileImportedNetNames( *board, netlist, reporter );

    BOOST_CHECK_EQUAL( result.m_renamed, 1 );

    const std::map<wxString, wxString> expected = { { original, renamed } };
    BOOST_CHECK( result.m_renames == expected );
    BOOST_CHECK( board->FindNet( renamed ) );
}

// A pad for which the schematic has no pin, and a pin for which the footprint has no pad, say nothing about how
// the two documents divide the nets
BOOST_AUTO_TEST_CASE( PadsAndPinsOfOneSideOnlyDoNotMakeANetDiffer )
{
    const wxString original = wxS( "Net-(Q6-Pad2)" );
    const wxString renamed = wxS( "Net-(Q6-B)" );

    NETLIST netlist;
    bool    isPadLeftOut = false;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        COMPONENT* component = new COMPONENT( LIB_ID(), footprint->GetReference(), wxS( "V" ), KIID_PATH(), {} );
        netlist.AddComponent( component );

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() <= 0 )
                continue;

            if( pad->GetNetname() != original )
            {
                component->AddNet( pad->GetNumber(), pad->GetNetname(), wxEmptyString, wxEmptyString );
            }
            else if( !isPadLeftOut )
            {
                // this pad has no pin in the symbol, and the net has a pin which has no pad
                isPadLeftOut = true;
                component->AddNet( wxS( "NO_PAD" ), renamed, wxEmptyString, wxEmptyString );
            }
            else
            {
                component->AddNet( pad->GetNumber(), renamed, wxEmptyString, wxEmptyString );
            }
        }
    }

    BOOST_REQUIRE( isPadLeftOut );

    WX_STRING_REPORTER   reporter;
    NET_RECONCILE_RESULT result = ReconcileImportedNetNames( *board, netlist, reporter );

    BOOST_CHECK_EQUAL( result.m_conflicting, 0 );
    BOOST_CHECK( board->FindNet( renamed ) );
}

BOOST_AUTO_TEST_CASE( EachNetWhichDiffersIsNamed )
{
    NETLIST netlist;

    // the schematic joins every pin into one net
    for( FOOTPRINT* footprint : board->Footprints() )
    {
        COMPONENT* component = new COMPONENT( LIB_ID(), footprint->GetReference(), wxS( "V" ), KIID_PATH(), {} );
        netlist.AddComponent( component );

        for( PAD* pad : footprint->Pads() )
            component->AddNet( pad->GetNumber(), wxS( "ALL" ), wxEmptyString, wxEmptyString );
    }

    WX_STRING_REPORTER   reporter;
    NET_RECONCILE_RESULT result = ReconcileImportedNetNames( *board, netlist, reporter );

    BOOST_CHECK_GT( result.m_conflicting, 5 );
    BOOST_CHECK_EQUAL( result.m_differing.size(), static_cast<size_t>( result.m_conflicting ) );

    for( const wxString& net : result.m_differing )
        BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "'" ) + net + wxS( "'" ) ), net );
}

// Two channels of one reference are told apart by their paths, also once the references are linked
BOOST_AUTO_TEST_CASE( PartsOfOneReferenceAreMatchedByPath )
{
    const wxString original = wxS( "Net-(Q6-Pad2)" );
    const wxString renamed = wxS( "Net-(Q6-B)" );

    FOOTPRINT* first = board->FindFootprintByReference( wxS( "Q6" ) );
    FOOTPRINT* second = board->FindFootprintByReference( wxS( "Q3" ) );
    BOOST_REQUIRE( first && second );
    second->SetReference( wxS( "Q6" ) );

    NETLIST                         netlist;
    std::map<FOOTPRINT*, KIID_PATH> paths;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        KIID_PATH sheet;
        sheet.push_back( KIID() );
        KIID symbol;

        KIID_PATH path = sheet;
        path.push_back( symbol );
        footprint->SetPath( path );
        paths.emplace( footprint, path );

        COMPONENT* component =
                new COMPONENT( LIB_ID(), footprint->GetReference(), wxS( "V" ), sheet, std::vector<KIID>{ symbol } );
        netlist.AddComponent( component );

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() > 0 )
            {
                component->AddNet( pad->GetNumber(), pad->GetNetname() == original ? renamed : pad->GetNetname(),
                                   wxEmptyString, wxEmptyString );
            }
        }
    }

    WX_STRING_REPORTER      reporter;
    IMPORT_RECONCILE_RESULT result = ReconcileImportedBoard( *board, netlist, reporter );

    BOOST_CHECK_EQUAL( result.m_nets.m_renamed, 1 );
    BOOST_CHECK_EQUAL( result.m_nets.m_conflicting, 0 );
    BOOST_CHECK( board->FindNet( renamed ) );
    BOOST_CHECK( first->GetPath() == paths.at( first ) );
    BOOST_CHECK( second->GetPath() == paths.at( second ) );
}

// A pin the schematic gives no net name is still a pin: a board net which joins its pad to others differs
BOOST_AUTO_TEST_CASE( APinWithoutANetNameStillCounts )
{
    const wxString original = wxS( "Net-(Q6-Pad2)" );

    NETLIST netlist;
    bool    isUnnamed = false;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        COMPONENT* component = new COMPONENT( LIB_ID(), footprint->GetReference(), wxS( "V" ), KIID_PATH(), {} );
        netlist.AddComponent( component );

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() <= 0 )
                continue;

            wxString name = pad->GetNetname();

            if( name == original && !isUnnamed )
            {
                isUnnamed = true;
                name.clear();
            }

            component->AddNet( pad->GetNumber(), name, wxEmptyString, wxEmptyString );
        }
    }

    BOOST_REQUIRE( isUnnamed );

    WX_STRING_REPORTER   reporter;
    NET_RECONCILE_RESULT result = ReconcileImportedNetNames( *board, netlist, reporter );

    BOOST_CHECK_EQUAL( result.m_conflicting, 1 );
    BOOST_CHECK( result.m_differing == std::vector<wxString>{ original } );
}

// Where two channels have traded references, a footprint is the part's whose path it carries: its sheet and fields
// come from that part, and its nets are matched against that part's pins
BOOST_AUTO_TEST_CASE( TradedReferencesFollowThePath )
{
    const wxString original = wxS( "Net-(Q6-Pad2)" );
    const wxString renamed = wxS( "Net-(Q6-B)" );

    FOOTPRINT* first = board->FindFootprintByReference( wxS( "Q6" ) );
    FOOTPRINT* second = board->FindFootprintByReference( wxS( "Q3" ) );
    BOOST_REQUIRE( first && second );

    NETLIST                         netlist;
    std::map<FOOTPRINT*, KIID_PATH> paths;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        KIID_PATH sheet;
        sheet.push_back( KIID() );
        KIID symbol;

        KIID_PATH path = sheet;
        path.push_back( symbol );
        footprint->SetPath( path );
        paths.emplace( footprint, path );

        wxString reference = footprint->GetReference();

        if( footprint == first )
            reference = wxS( "Q3" );
        else if( footprint == second )
            reference = wxS( "Q6" );

        COMPONENT* component = new COMPONENT( LIB_ID(), reference, wxS( "V" ), sheet, std::vector<KIID>{ symbol } );
        netlist.AddComponent( component );

        // the part is told by the footprint it is placed as
        const wxString channel = footprint == first    ? wxS( "first" )
                                 : footprint == second ? wxS( "second" )
                                                       : wxS( "" );

        component->SetHumanReadablePath( wxS( "/" ) + channel + wxS( "/" ) );
        component->SetProperties( { { wxS( "Sheetfile" ), channel + wxS( ".kicad_sch" ) } } );
        component->SetFields( { { wxS( "Channel" ), channel } } );

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() > 0 )
            {
                component->AddNet( pad->GetNumber(), pad->GetNetname() == original ? renamed : pad->GetNetname(),
                                   wxEmptyString, wxEmptyString );
            }
        }
    }

    WX_STRING_REPORTER      reporter;
    IMPORT_RECONCILE_RESULT result = ReconcileImportedBoard( *board, netlist, reporter );

    BOOST_CHECK_EQUAL( result.m_nets.m_renamed, 1 );
    BOOST_CHECK_EQUAL( result.m_nets.m_conflicting, 0 );
    BOOST_CHECK( board->FindNet( renamed ) );

    for( const auto& [footprint, channel] :
         { std::pair( first, wxString( wxS( "first" ) ) ), std::pair( second, wxString( wxS( "second" ) ) ) } )
    {
        BOOST_TEST_CONTEXT( channel )
        {
            BOOST_CHECK( footprint->GetPath() == paths.at( footprint ) );
            BOOST_CHECK_EQUAL( footprint->GetSheetname(), wxS( "/" ) + channel + wxS( "/" ) );
            BOOST_CHECK_EQUAL( footprint->GetSheetfile(), channel + wxS( ".kicad_sch" ) );
            BOOST_REQUIRE( footprint->HasField( wxS( "Channel" ) ) );
            BOOST_CHECK_EQUAL( footprint->GetField( wxS( "Channel" ) )->GetText(), channel );
        }
    }
}

BOOST_AUTO_TEST_CASE( InvalidMappingsLeaveEveryNetUnchanged )
{
    const wxString first = wxS( "Net-(Q6-Pad2)" );
    const wxString second = wxS( "Net-(Q6-Pad3)" );
    BOOST_REQUIRE( board->FindNet( first ) );
    BOOST_REQUIRE( board->FindNet( second ) );
    BOOST_REQUIRE( board->FindNet( wxS( "GND" ) ) );
    std::vector<std::tuple<NETINFO_ITEM*, int, wxString>> before;

    for( NETINFO_ITEM* net : board->GetNetInfo() )
        before.emplace_back( net, net->GetNetCode(), net->GetNetname() );

    const std::vector<std::map<wxString, wxString>> invalid = {
        { { first, wxS( "Net-(Q6-B)" ) }, { second, wxS( "GND" ) } },
        { { first, wxS( "Net-(Q6-B)" ) }, { second, wxS( "Net-(Q6-B)" ) } },
        { { first, wxS( "Net-(Q6-B)" ) }, { second, wxString() } },
        { { wxString(), wxS( "Net-(Q6-B)" ) } }
    };

    for( const auto& names : invalid )
    {
        WX_STRING_REPORTER reporter;
        BOOST_CHECK( !ApplyImportedNetNameMap( *board, names, reporter ) );
        BOOST_CHECK( !reporter.GetMessages().IsEmpty() );
        BOOST_CHECK_EQUAL( board->GetNetInfo().GetNetCount(), before.size() );

        for( const auto& [net, code, name] : before )
        {
            BOOST_CHECK_EQUAL( net->GetNetname(), name );
            BOOST_CHECK_EQUAL( net->GetNetCode(), code );
            BOOST_CHECK( board->FindNet( name ) == net );
            BOOST_CHECK( board->FindNet( code ) == net );
        }
    }
}

BOOST_AUTO_TEST_CASE( SimultaneousNameSwapPreservesNetIdentity )
{
    const wxString first = wxS( "Net-(Q6-Pad2)" );
    const wxString second = wxS( "Net-(Q6-Pad3)" );
    NETINFO_ITEM*  firstNet = board->FindNet( first );
    NETINFO_ITEM*  secondNet = board->FindNet( second );
    BOOST_REQUIRE( firstNet && secondNet );
    const int          firstCode = firstNet->GetNetCode();
    const int          secondCode = secondNet->GetNetCode();
    WX_STRING_REPORTER reporter;
    BOOST_REQUIRE( ApplyImportedNetNameMap( *board, { { first, second }, { second, first } }, reporter ) );
    BOOST_CHECK( board->FindNet( first ) == secondNet );
    BOOST_CHECK( board->FindNet( second ) == firstNet );
    BOOST_CHECK( board->FindNet( firstCode ) == firstNet );
    BOOST_CHECK( board->FindNet( secondCode ) == secondNet );
}

BOOST_AUTO_TEST_CASE( ExactNetclassAssignmentsFollowRenamedNets )
{
    const wxString original = wxS( "/ATN_IN" );
    const wxString renamed = wxS( "/RENAMED_ATN_IN" );
    NETINFO_ITEM*  net = board->FindNet( original );
    BOOST_REQUIRE( net );
    auto netSettings = board->GetDesignSettings().m_NetSettings;
    BOOST_REQUIRE( netSettings );
    const auto assignedClass = netSettings->GetEffectiveNetClass( original );
    BOOST_REQUIRE_EQUAL( assignedClass->GetName(), wxString( "HV" ) );
    BOOST_REQUIRE( netSettings->GetEffectiveNetClass( renamed ) == netSettings->GetDefaultNetclass() );
    const NETCLASS*                            netClass = net->GetNetClass();
    std::vector<std::pair<wxString, wxString>> expectedPatterns;

    for( const auto& [matcher, name] : netSettings->GetNetclassPatternAssignments() )
        expectedPatterns.emplace_back( matcher->GetPattern() == original ? renamed : matcher->GetPattern(), name );

    WX_STRING_REPORTER reporter;
    BOOST_REQUIRE( ApplyImportedNetNameMap( *board, { { original, renamed } }, reporter ) );
    BOOST_CHECK( net->GetNetClass() == netClass );
    BOOST_CHECK( netSettings->GetEffectiveNetClass( renamed ) == assignedClass );
    BOOST_CHECK( netSettings->GetEffectiveNetClass( original ) == netSettings->GetDefaultNetclass() );
    std::vector<std::pair<wxString, wxString>> actualPatterns;

    for( const auto& [matcher, name] : netSettings->GetNetclassPatternAssignments() )
        actualPatterns.emplace_back( matcher->GetPattern(), name );

    BOOST_CHECK( actualPatterns == expectedPatterns );
    netSettings->ClearAllCaches();
    BOOST_CHECK( netSettings->GetEffectiveNetClass( renamed ) == assignedClass );
}

BOOST_AUTO_TEST_CASE( NetColorAssignmentsFollowRenamedNets )
{
    const wxString original = wxS( "/ATN_IN" );
    const wxString renamed = wxS( "/RECOLOURED_ATN_IN" );
    auto           netSettings = board->GetDesignSettings().m_NetSettings;
    BOOST_REQUIRE( netSettings );
    const KIGFX::COLOR4D colour( 0.25, 0.5, 0.75, 1.0 );
    netSettings->SetNetColorAssignment( original, colour );

    WX_STRING_REPORTER reporter;
    BOOST_REQUIRE( ApplyImportedNetNameMap( *board, { { original, renamed } }, reporter ) );

    const auto& colours = netSettings->GetNetColorAssignments();
    BOOST_CHECK_EQUAL( colours.count( original ), 0 );
    BOOST_REQUIRE_EQUAL( colours.count( renamed ), 1 );
    BOOST_CHECK( colours.at( renamed ) == colour );
}


BOOST_AUTO_TEST_SUITE_END()
