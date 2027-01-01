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
 * @file test_sch_sheet_tabs.cpp
 * Test of the set of sheet tabs the schematic editor shows, against the navigation that drives it.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <widgets/sch_sheet_tabs.h>

#include <schematic.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>


namespace
{
SCH_SHEET_TAB_SHEET sheet( const wxString& aKey, const wxString& aName )
{
    return SCH_SHEET_TAB_SHEET{ aKey, aName, wxS( "/" ) + aName + wxS( "/" ) };
}


/// A hierarchy of the root, two sheets under it and one under the second
std::vector<SCH_SHEET_TAB_SHEET> hierarchy()
{
    return { sheet( wxS( "/r" ), wxS( "top.kicad_sch" ) ), sheet( wxS( "/r/power" ), wxS( "Power" ) ),
             sheet( wxS( "/r/mcu" ), wxS( "MCU" ) ), sheet( wxS( "/r/mcu/usb" ), wxS( "USB" ) ) };
}


/// What the editor does: a sheet shown is a tab raised, and a tab closed shows the one that takes its place
struct NAVIGATION
{
    NAVIGATION() :
            tabs( hierarchy().front() ),
            current( wxS( "/r" ) )
    {
    }

    void Navigate( const wxString& aKey )
    {
        for( const SCH_SHEET_TAB_SHEET& entry : hierarchy() )
        {
            if( entry.key == aKey )
            {
                current = aKey;
                tabs.Show( entry );
            }
        }
    }

    bool CloseTab( const wxString& aKey )
    {
        wxString successor;

        if( !tabs.Close( aKey, &successor ) )
            return false;

        if( !successor.IsEmpty() )
            Navigate( successor );

        return true;
    }

    SCH_SHEET_TAB_SET tabs;
    wxString          current;
};
} // namespace


BOOST_AUTO_TEST_SUITE( SchSheetTabs )


BOOST_AUTO_TEST_CASE( StartsWithTheRootAlone )
{
    NAVIGATION editor;

    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 1u );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Title( 0 ), wxS( "top.kicad_sch" ) );
}


BOOST_AUTO_TEST_CASE( NavigatingOpensAndRaises )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/mcu" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 2u );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r/mcu" ) );

    editor.Navigate( wxS( "/r/mcu/usb" ) );
    editor.Navigate( wxS( "/r" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 3u );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r" ) );

    // Going back to a sheet already open raises its tab and adds none
    editor.Navigate( wxS( "/r/mcu" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 3u );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r/mcu" ) );

    // The tabs are in the order the sheets were first opened
    const std::vector<wxString> expected = { wxS( "top.kicad_sch" ), wxS( "MCU" ), wxS( "USB" ) };
    BOOST_CHECK( editor.tabs.Titles() == expected );
}


BOOST_AUTO_TEST_CASE( ClosingTheActiveTabShowsTheNeighbor )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );
    editor.Navigate( wxS( "/r/mcu" ) );
    editor.Navigate( wxS( "/r/mcu/usb" ) );
    editor.Navigate( wxS( "/r/mcu" ) );

    // The tab that takes its place is the one to its right
    BOOST_CHECK( editor.CloseTab( wxS( "/r/mcu" ) ) );
    BOOST_CHECK_EQUAL( editor.current, wxS( "/r/mcu/usb" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 3u );

    // And at the end of the strip, the one before
    BOOST_CHECK( editor.CloseTab( wxS( "/r/mcu/usb" ) ) );
    BOOST_CHECK_EQUAL( editor.current, wxS( "/r/power" ) );
}


BOOST_AUTO_TEST_CASE( ClosingAnotherTabKeepsTheSheetShown )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );
    editor.Navigate( wxS( "/r/mcu" ) );

    BOOST_CHECK( editor.CloseTab( wxS( "/r/power" ) ) );
    BOOST_CHECK_EQUAL( editor.current, wxS( "/r/mcu" ) );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r/mcu" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 2u );
}


BOOST_AUTO_TEST_CASE( TheRootCannotBeClosed )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );

    BOOST_CHECK( !editor.CloseTab( wxS( "/r" ) ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 2u );
    BOOST_CHECK_EQUAL( editor.current, wxS( "/r/power" ) );

    // Nor a tab that is not open
    BOOST_CHECK( !editor.CloseTab( wxS( "/r/mcu" ) ) );
}


BOOST_AUTO_TEST_CASE( AClosedSheetOpensAgain )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );
    BOOST_CHECK( editor.CloseTab( wxS( "/r/power" ) ) );
    BOOST_CHECK_EQUAL( editor.current, wxS( "/r" ) );

    editor.Navigate( wxS( "/r/power" ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 2u );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r/power" ) );
}


BOOST_AUTO_TEST_CASE( RenamingASheetRenamesItsTab )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );

    std::vector<SCH_SHEET_TAB_SHEET> renamed = hierarchy();
    renamed[1] = sheet( wxS( "/r/power" ), wxS( "Supply" ) );

    BOOST_CHECK( editor.tabs.Reconcile( renamed ) );
    BOOST_CHECK_EQUAL( editor.tabs.Title( 1 ), wxS( "Supply" ) );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r/power" ) );

    // Nothing changed the second time
    BOOST_CHECK( !editor.tabs.Reconcile( renamed ) );
}


BOOST_AUTO_TEST_CASE( ADeletedSheetLosesItsTab )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );
    editor.Navigate( wxS( "/r/mcu" ) );
    editor.Navigate( wxS( "/r/mcu/usb" ) );

    // The sheet shown is deleted, with the one under it
    std::vector<SCH_SHEET_TAB_SHEET> remaining = { hierarchy()[0], hierarchy()[1] };

    BOOST_CHECK( editor.tabs.Reconcile( remaining ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 2u );
    BOOST_CHECK_EQUAL( editor.tabs.Find( wxS( "/r/mcu" ) ), -1 );
    BOOST_CHECK_EQUAL( editor.tabs.Find( wxS( "/r/mcu/usb" ) ), -1 );

    // The active tab went with it, to the root
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/r" ) );
}


BOOST_AUTO_TEST_CASE( AnotherSchematicKeepsOnlyTheRootTab )
{
    NAVIGATION editor;

    editor.Navigate( wxS( "/r/power" ) );

    const std::vector<SCH_SHEET_TAB_SHEET> other = { sheet( wxS( "/q" ), wxS( "other.kicad_sch" ) ) };

    BOOST_CHECK( editor.tabs.Reconcile( other ) );
    BOOST_CHECK_EQUAL( editor.tabs.Tabs().size(), 1u );
    BOOST_CHECK_EQUAL( editor.tabs.Title( 0 ), wxS( "other.kicad_sch" ) );
    BOOST_CHECK_EQUAL( editor.tabs.ActiveKey(), wxS( "/q" ) );
}


BOOST_AUTO_TEST_CASE( TwoSheetsOfOneNameAreToldApartByTheirPaths )
{
    SCH_SHEET_TAB_SET tabs( sheet( wxS( "/r" ), wxS( "top.kicad_sch" ) ) );

    tabs.Show( SCH_SHEET_TAB_SHEET{ wxS( "/r/a" ), wxS( "Channel" ), wxS( "/Left/Channel/" ) } );
    tabs.Show( SCH_SHEET_TAB_SHEET{ wxS( "/r/b" ), wxS( "Channel" ), wxS( "/Right/Channel/" ) } );

    BOOST_CHECK_EQUAL( tabs.Title( 1 ), wxS( "/Left/Channel/" ) );
    BOOST_CHECK_EQUAL( tabs.Title( 2 ), wxS( "/Right/Channel/" ) );
    BOOST_CHECK_EQUAL( tabs.Title( 0 ), wxS( "top.kicad_sch" ) );
}


// #1161: with several top-level sheets the one tab was named after the last of them, whichever was on screen
BOOST_AUTO_TEST_CASE( EachTopLevelSheetHasATabOfItsOwn )
{
    SCHEMATIC schematic( nullptr );
    SCH_SHEET first( &schematic );
    SCH_SHEET second( &schematic );

    for( auto [sheet, file] :
         { std::pair( &first, wxS( "first.kicad_sch" ) ), std::pair( &second, wxS( "second.kicad_sch" ) ) } )
    {
        sheet->SetScreen( new SCH_SCREEN( nullptr ) );
        sheet->GetScreen()->SetFileName( file );
    }

    SCH_SHEET_PATH firstPath;
    SCH_SHEET_PATH secondPath;
    firstPath.push_back( &first );
    secondPath.push_back( &second );

    // What the frame does as it loads a schematic, showing the first sheet
    SCH_SHEET_TAB_SET tabs( sheet( wxS( "/" ), wxEmptyString ) );
    tabs.Reconcile( { SchSheetTabEntry( firstPath ), SchSheetTabEntry( secondPath ) } );
    tabs.Show( SchSheetTabEntry( firstPath ) );

    BOOST_REQUIRE_EQUAL( tabs.Tabs().size(), 1u );
    BOOST_CHECK_EQUAL( tabs.Title( 0 ), wxS( "first.kicad_sch" ) );

    tabs.Show( SchSheetTabEntry( secondPath ) );

    BOOST_REQUIRE_EQUAL( tabs.Tabs().size(), 2u );
    BOOST_CHECK_EQUAL( tabs.Title( 0 ), wxS( "first.kicad_sch" ) );
    BOOST_CHECK_EQUAL( tabs.Title( 1 ), wxS( "second.kicad_sch" ) );

    // A change of page numbers puts the second sheet first: each tab stays with its sheet
    tabs.Reconcile( { SchSheetTabEntry( secondPath ), SchSheetTabEntry( firstPath ) } );

    BOOST_REQUIRE_EQUAL( tabs.Tabs().size(), 2u );
    BOOST_CHECK_EQUAL( tabs.Title( 0 ), wxS( "first.kicad_sch" ) );
    BOOST_CHECK_EQUAL( tabs.Title( 1 ), wxS( "second.kicad_sch" ) );
}


BOOST_AUTO_TEST_SUITE_END()
