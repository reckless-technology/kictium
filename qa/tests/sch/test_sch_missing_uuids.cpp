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

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <kiid.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <sch_item.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <settings/settings_manager.h>
#include <wx_filename.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>

// A schematic file whose items were saved without UUIDs gives them UUIDs derived from the file and the items, never
// random ones, so loading it twice gives the same UUIDs and it saves the same way each time (#851). UUIDs the file has
// are kept.

namespace
{
/// A scratch folder, removed with everything in it
struct TEMP_FOLDER
{
    TEMP_FOLDER()
    {
        wxFileName fileName( wxFileName::CreateTempFileName( wxS( "sch_missing_uuids" ) ) );
        wxRemoveFile( fileName.GetFullPath() );
        m_path = fileName.GetFullPath();
        wxFileName::Mkdir( m_path, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );
    }

    ~TEMP_FOLDER() { wxFileName::Rmdir( m_path, wxPATH_RMDIR_RECURSIVE ); }

    wxString path( const wxString& aRelative ) const
    {
        wxFileName fileName( m_path + wxFileName::GetPathSeparator() + aRelative );
        fileName.Normalize( wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE );
        return fileName.GetFullPath();
    }

    void write( const wxString& aRelative, const std::string& aText ) const
    {
        wxFileName fileName( path( aRelative ) );
        wxFileName::Mkdir( fileName.GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );
        wxFFile file( fileName.GetFullPath(), wxS( "wb" ) );
        file.Write( aText.data(), aText.size() );
    }

    wxString m_path;
};


std::string readFile( const wxString& aPath )
{
    wxFFile     file( aPath, wxS( "rb" ) );
    std::string text;

    if( file.IsOpened() )
    {
        text.resize( static_cast<size_t>( file.Length() ) );
        file.Read( text.data(), text.size() );
    }

    return text;
}


/// A loaded schematic and the project it needs
struct LOADED
{
    explicit LOADED( const wxString& aRootFile )
    {
        m_settingsManager.LoadProject( "" );
        m_schematic = std::make_unique<SCHEMATIC>( &m_settingsManager.Prj() );
        m_schematic->Reset();
        SCH_SHEET* defaultSheet = m_schematic->GetTopLevelSheet( 0 );

        SCH_IO_KICAD_SEXPR io;
        m_root = io.LoadSchematicFile( aRootFile, m_schematic.get() );
        BOOST_REQUIRE( m_root );
        m_schematic->AddTopLevelSheet( m_root );
        m_schematic->RemoveTopLevelSheet( defaultSheet );
        delete defaultSheet;
    }

    /// The UUIDs of the screens, their items, the sheets' pins and the symbols' pins, by the screen's file name
    std::map<wxString, std::vector<KIID>> uuids() const
    {
        std::map<wxString, std::vector<KIID>> found;
        SCH_SCREENS                           screens( m_root );

        for( SCH_SCREEN* screen = screens.GetFirst(); screen; screen = screens.GetNext() )
        {
            std::vector<KIID>& list = found[wxFileName( screen->GetFileName() ).GetFullPath( wxPATH_UNIX )];
            list.push_back( screen->GetUuid() );

            for( SCH_ITEM* item : screen->Items() )
            {
                list.push_back( item->m_Uuid );

                if( item->Type() == SCH_SHEET_T )
                {
                    for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
                        list.push_back( pin->m_Uuid );
                }
                else if( item->Type() == SCH_SYMBOL_T )
                {
                    for( const std::unique_ptr<SCH_PIN>& pin : static_cast<SCH_SYMBOL*>( item )->GetRawPins() )
                        list.push_back( pin->m_Uuid );
                }
            }

            std::sort( list.begin(), list.end() );
        }

        return found;
    }

    /// The root screen saved, as the bytes of its file
    std::string saved( const wxString& aFile ) const
    {
        SCH_IO_KICAD_SEXPR io;
        io.SaveSchematicFile( aFile, m_root, m_schematic.get() );
        return readFile( aFile );
    }

    SETTINGS_MANAGER           m_settingsManager;
    std::unique_ptr<SCHEMATIC> m_schematic;
    SCH_SHEET*                 m_root = nullptr;
};


/// A sheet file with a wire, a junction and a label, none with a UUID, and no UUID of its own
const std::string SUB_SHEET = R"((kicad_sch (version 20231120) (generator "eeschema") (generator_version "8.0")
  (paper "A4")
  (lib_symbols)
  (wire (pts (xy 0 0) (xy 10.16 0)) (stroke (width 0) (type default)))
  (junction (at 10.16 0) (diameter 0) (color 0 0 0 0))
  (label "N1" (at 5.08 0 0) (fields_autoplaced yes) (effects (font (size 1.27 1.27)) (justify left bottom)))
)
)";


/// A root with two sheets whose files have the same name, in two folders, and no UUIDs anywhere
std::string rootWithTwoSheets()
{
    auto sheet = []( const char* aName, const char* aFile, int aY )
    {
        const std::string y = std::to_string( aY );
        return std::string( "  (sheet (at 25.4 " ) + y + ") (size 20.32 10.16) (fields_autoplaced yes)\n"
               + "    (stroke (width 0.1524) (type solid)) (fill (color 0 0 0 0.0000))\n"
               + "    (property \"Sheetname\" \"" + aName + "\" (at 25.4 " + y
               + " 0) (effects (font (size 1.27 1.27)) (justify left bottom)))\n" + "    (property \"Sheetfile\" \""
               + aFile + "\" (at 25.4 " + std::to_string( aY + 10 )
               + " 0) (effects (font (size 1.27 1.27)) (justify left top)))\n  )\n";
    };

    return "(kicad_sch (version 20231120) (generator \"eeschema\") (generator_version \"8.0\")\n"
           "  (paper \"A4\")\n  (lib_symbols)\n"
           + sheet( "A", "a/sub.kicad_sch", 25 ) + sheet( "B", "b/sub.kicad_sch", 50 ) + ")\n";
}


void writeHierarchy( const TEMP_FOLDER& aFolder )
{
    aFolder.write( wxS( "root.kicad_sch" ), rootWithTwoSheets() );
    aFolder.write( wxS( "a/sub.kicad_sch" ), SUB_SHEET );
    aFolder.write( wxS( "b/sub.kicad_sch" ), SUB_SHEET );
}


/// The UUIDs of a loaded hierarchy, by each screen's path from the root's folder
std::map<wxString, std::vector<KIID>> relativeUuids( const LOADED& aLoaded, const TEMP_FOLDER& aFolder )
{
    std::map<wxString, std::vector<KIID>> relative;

    // Both normalized alike: the loader names its screens in the long form, and on Windows a temporary folder can
    // come in a short one (RUNNER~1)
    wxFileName folder = wxFileName::DirName( aFolder.m_path );
    folder.Normalize( FN_NORMALIZE_FLAGS );

    for( const auto& [file, uuids] : aLoaded.uuids() )
    {
        wxFileName name( file );
        name.Normalize( FN_NORMALIZE_FLAGS );
        name.MakeRelativeTo( folder.GetPath() );
        relative[name.GetFullPath( wxPATH_UNIX )] = uuids;
    }

    return relative;
}


/// The keys of \a aUuids, for a message when one is missing
wxString keysOf( const std::map<wxString, std::vector<KIID>>& aUuids )
{
    wxString keys;

    for( const auto& [file, uuids] : aUuids )
        keys += ( keys.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) + file;

    return keys;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SchMissingUuids )


// The issue's own file: 7 UUIDs, and none for the file itself. Copies in two folders load with the same UUIDs and save
// to the same bytes, and the file's own UUIDs are kept
BOOST_AUTO_TEST_CASE( AFileWithoutUuidsSavesTheSameFromAnyFolder )
{
    const wxString source =
            wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "stacked_pin_nomenclature.kicad_sch" );
    const std::string original = readFile( source );
    BOOST_REQUIRE( !original.empty() );

    TEMP_FOLDER first;
    TEMP_FOLDER second;
    first.write( wxS( "stacked.kicad_sch" ), original );
    second.write( wxS( "stacked.kicad_sch" ), original );

    LOADED      firstLoad( first.path( wxS( "stacked.kicad_sch" ) ) );
    LOADED      secondLoad( second.path( wxS( "stacked.kicad_sch" ) ) );
    std::string firstSaved = firstLoad.saved( first.path( wxS( "saved.kicad_sch" ) ) );
    std::string secondSaved = secondLoad.saved( second.path( wxS( "saved.kicad_sch" ) ) );

    BOOST_CHECK( !firstSaved.empty() );
    BOOST_CHECK_MESSAGE( firstSaved == secondSaved, "two loads of the same file save differently" );

    // Every UUID the file has is still there
    size_t kept = 0;

    for( size_t at = original.find( "(uuid \"" ); at != std::string::npos; at = original.find( "(uuid \"", at + 1 ) )
    {
        const std::string uuid = original.substr( at + 7, 36 );
        BOOST_CHECK_MESSAGE( firstSaved.find( uuid ) != std::string::npos, "the file's UUID " << uuid << " is lost" );
        kept++;
    }

    BOOST_CHECK_GT( kept, 0u );
}


// Two sheet files of the same name in different folders, without UUIDs, get distinct UUIDs throughout: the screen's
// name is its path from the root's folder, not its file name. A copy of the hierarchy in another folder gets the same
BOOST_AUTO_TEST_CASE( SameNamedSheetsInTwoFoldersGetDistinctUuids )
{
    TEMP_FOLDER first;
    TEMP_FOLDER second;
    writeHierarchy( first );
    writeHierarchy( second );

    LOADED                                firstLoad( first.path( wxS( "root.kicad_sch" ) ) );
    std::map<wxString, std::vector<KIID>> uuids = relativeUuids( firstLoad, first );

    BOOST_REQUIRE_EQUAL( uuids.size(), 3u );
    BOOST_REQUIRE_MESSAGE( uuids.count( wxS( "a/sub.kicad_sch" ) ), "loaded files: " << keysOf( uuids ) );
    BOOST_REQUIRE_MESSAGE( uuids.count( wxS( "b/sub.kicad_sch" ) ), "loaded files: " << keysOf( uuids ) );
    BOOST_CHECK_EQUAL( uuids[wxS( "a/sub.kicad_sch" )].size(), 4u ); // the screen, a wire, a junction, a label

    std::set<KIID> all;
    size_t         count = 0;

    for( const auto& [file, list] : uuids )
    {
        for( const KIID& uuid : list )
        {
            BOOST_CHECK( uuid != niluuid );
            all.insert( uuid );
            count++;
        }
    }

    BOOST_CHECK_EQUAL( all.size(), count );

    LOADED secondLoad( second.path( wxS( "root.kicad_sch" ) ) );
    BOOST_CHECK( relativeUuids( secondLoad, second ) == uuids );
}


// A sheet file's identity comes from the names the schematics write, never the filesystem: '\\' reads as '/', "." and
// "dir/.." collapse, letter case is kept, and an absolute name stands alone. The same on every platform
BOOST_AUTO_TEST_CASE( ASheetFilesIdentityIsTheSameOnEveryPlatform )
{
    auto identity = []( const char* aParentFolder, const char* aWritten )
    {
        return SCH_IO_KICAD_SEXPR::SheetFileIdentity( wxString::FromUTF8( aParentFolder ),
                                                      wxString::FromUTF8( aWritten ) );
    };

    BOOST_CHECK_EQUAL( identity( "", "root.kicad_sch" ), wxString( wxS( "root.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "", "a/sub.kicad_sch" ), wxString( wxS( "a/sub.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "", "a\\Sub.Kicad_Sch" ), wxString( wxS( "a/Sub.Kicad_Sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "a", "Power\\Supply.kicad_sch" ), wxString( wxS( "a/Power/Supply.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "a", "../b/./Sub.kicad_sch" ), wxString( wxS( "b/Sub.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "a/b", "c\\..\\d.kicad_sch" ), wxString( wxS( "a/b/d.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "", "../shared/x.kicad_sch" ), wxString( wxS( "../shared/x.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "a", "/library/x.kicad_sch" ), wxString( wxS( "/library/x.kicad_sch" ) ) );
    BOOST_CHECK_EQUAL( identity( "a", "C:\\library\\x.kicad_sch" ), wxString( wxS( "C:/library/x.kicad_sch" ) ) );

    // A name built with this platform's own separator gives the same bytes as one written with '/'
    const wxString native = wxString( wxS( "a" ) ) + wxFileName::GetPathSeparator() + wxS( "sub.kicad_sch" );
    BOOST_CHECK_EQUAL( SCH_IO_KICAD_SEXPR::SheetFileIdentity( wxEmptyString, native ),
                       wxString( wxS( "a/sub.kicad_sch" ) ) );
}


// A UUID made for an item never takes one the file has, or one made for another item
BOOST_AUTO_TEST_CASE( MadeUuidsDoNotCollideWithReadOnes )
{
    TEMP_FOLDER folder;

    // A wire with the UUID the first item without one would be given in this file
    const KIID  screen = KIID::FromName( "kicad_sch/clash.kicad_sch" );
    const KIID  firstMade = KIID::FromName( screen.AsStdString() + "/0" );
    std::string text = SUB_SHEET;
    text.insert( text.rfind( ')' ),
                 "  (wire (pts (xy 0 2.54) (xy 10.16 2.54)) (stroke (width 0) (type default)) (uuid \""
                         + firstMade.AsStdString() + "\"))\n" );
    folder.write( wxS( "clash.kicad_sch" ), text );

    LOADED                                load( folder.path( wxS( "clash.kicad_sch" ) ) );
    std::map<wxString, std::vector<KIID>> uuids = load.uuids();
    BOOST_REQUIRE_EQUAL( uuids.size(), 1u );

    const std::vector<KIID>& list = uuids.begin()->second;
    BOOST_CHECK_EQUAL( list.size(), 5u );
    BOOST_CHECK_EQUAL( std::set<KIID>( list.begin(), list.end() ).size(), list.size() );
    BOOST_CHECK( std::find( list.begin(), list.end(), firstMade ) != list.end() );
}


// A pin with no UUID of its own takes one derived from its symbol's, its number and which of the pins of that number it
// is: stable, and distinct for each
BOOST_AUTO_TEST_CASE( APinsDerivedUuidIsStableAndDistinct )
{
    const KIID symbol = KIID::FromName( "a symbol" );
    const KIID other = KIID::FromName( "another symbol" );

    BOOST_CHECK( SCH_SYMBOL::DerivedPinUuid( symbol, wxS( "1" ), 0 )
                 == SCH_SYMBOL::DerivedPinUuid( symbol, wxS( "1" ), 0 ) );

    std::set<KIID> distinct = { SCH_SYMBOL::DerivedPinUuid( symbol, wxS( "1" ), 0 ),
                                SCH_SYMBOL::DerivedPinUuid( symbol, wxS( "2" ), 0 ),
                                SCH_SYMBOL::DerivedPinUuid( symbol, wxS( "2" ), 1 ),
                                SCH_SYMBOL::DerivedPinUuid( other, wxS( "1" ), 0 ) };
    BOOST_CHECK_EQUAL( distinct.size(), 4u );
}


// The pins a symbol makes from its library symbol, as at linking, take the derived UUIDs, the second of two pins that
// share a number its own
BOOST_AUTO_TEST_CASE( PinsMadeFromTheLibrarySymbolTakeDerivedUuids )
{
    LIB_SYMBOL library( wxS( "PART" ), nullptr );

    for( const wxChar* number : { wxS( "1" ), wxS( "2" ), wxS( "2" ) } )
    {
        SCH_PIN* pin = new SCH_PIN( &library );
        pin->SetNumber( number );
        library.AddDrawItem( pin );
    }

    SCH_SYMBOL symbol( library, LIB_ID( wxS( "lib" ), wxS( "PART" ) ), nullptr, 1 );

    std::map<wxString, size_t> occurrences;

    BOOST_REQUIRE_EQUAL( symbol.GetRawPins().size(), 3u );

    for( const std::unique_ptr<SCH_PIN>& pin : symbol.GetRawPins() )
    {
        const size_t occurrence = occurrences[pin->GetNumber()]++;
        BOOST_CHECK( pin->m_Uuid == SCH_SYMBOL::DerivedPinUuid( symbol.m_Uuid, pin->GetNumber(), occurrence ) );
    }
}


BOOST_AUTO_TEST_SUITE_END()
