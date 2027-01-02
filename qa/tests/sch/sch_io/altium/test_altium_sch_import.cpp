/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <bus_alias.h>
#include <connection_graph.h>
#include <erc/erc.h>
#include <font/font.h>
#include <font/outline_font.h>
#include <lib_id.h>
#include <reporter.h>
#include <netclass.h>
#include <project.h>
#include <project/net_settings.h>
#include <project/project_file.h>
#include <lib_symbol.h>
#include <drawing_sheet/ds_data_item.h>
#include <drawing_sheet/ds_data_model.h>
#include <embedded_files.h>
#include <sch_connection.h>
#include <sch_junction.h>
#include <sch_pin.h>
#include <sch_shape.h>
#include <sch_text.h>
#include <sch_textbox.h>
#include <schematic.h>
#include <sch_io/altium/sch_io_altium.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <sch_label.h>
#include <sch_no_connect.h>
#include <sch_line.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <settings/settings_manager.h>
#include <import_proj_properties.h>
#include <libraries/library_manager.h>
#include <libraries/library_table.h>
#include <pgm_base.h>

#include <wx/ffile.h>
#include <wx/wfstream.h>

#include <cstring>
#include <map>
#include <optional>
#include <algorithm>
#include <set>
#include <vector>


namespace
{

struct ALTIUM_SCH_IMPORT_FIXTURE
{
    ALTIUM_SCH_IMPORT_FIXTURE() :
            m_loadInfoScope( &NULL_REPORTER::GetInstance() ),
            m_schematic( nullptr )
    {
        m_settingsManager.LoadProject( "" );
        m_schematic.SetProject( &m_settingsManager.Prj() );
        m_schematic.Reset();
    }

    ~ALTIUM_SCH_IMPORT_FIXTURE() { m_schematic.Reset(); }

    wxString dataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue22943/" ) + aName;
    }

    wxString issue24861DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue24861/" ) + aName;
    }

    wxString issue22908DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue22908/" ) + aName;
    }

    wxString ticket1303DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/ticket1303/" ) + aName;
    }

    wxString issue26127DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue26127/" ) + aName;
    }

    wxString issue26126DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue26126/" ) + aName;
    }

    wxString issue26009DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue26009/" ) + aName;
    }

    wxString textPlacementDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/text_placement/" ) + aName;
    }

    wxString unannotatedDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/unannotated/" ) + aName;
    }

    wxString displayModeDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/display_mode/" ) + aName;
    }

    wxString pinTextDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/pin_text/" ) + aName;
    }

    wxString symbolGraphicsDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/symbol_graphics/" ) + aName;
    }

    wxString issue26130DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue26130/" ) + aName;
    }

    wxString issue1214DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue1214/" ) + aName;
    }

    wxString issue26128DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue26128/" ) + aName;
    }

    wxString netLabelBackslashDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/net_label_backslash/" ) + aName;
    }

    wxString wireStyleDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/wire_style/" ) + aName;
    }

    wxString textFramesDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/text_frames/" ) + aName;
    }

    wxString issue16903DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue16903/" ) + aName;
    }

    wxString issue19DataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/plugins/altium/issue19/" ) + aName;
    }

    wxString eDPAdapterDataFile( const wxString& aName ) const
    {
        return wxString::FromUTF8( KI_TEST::GetTestDataRootDir() + "pcb/plugins/altium/eDP_adapter_dvt1_source/" )
               + aName;
    }

    // The fixture project has no symbol libraries, so every symbol link fails by design
    LOAD_INFO_REPORTER_SCOPE m_loadInfoScope;
    SETTINGS_MANAGER         m_settingsManager;
    SCHEMATIC                m_schematic;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( AltiumSchImport, ALTIUM_SCH_IMPORT_FIXTURE )


// https://gitlab.com/kicad/code/kicad/-/issues/22943
// A component placed from an external Altium library must be addressed by a well-formed library
// id (source library nickname + real library reference) so it resolves against the library that
// project import registers, instead of the importer's internal per-placement name.
BOOST_AUTO_TEST_CASE( Issue22943_SourceLibrarySymbolLibId )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( dataFile( "1_cover.SchDoc" ), &m_schematic );
    BOOST_REQUIRE( rootSheet );
    BOOST_REQUIRE( rootSheet->GetScreen() );

    // The real reference names of every symbol contained in the source library.
    wxArrayString libNames;
    plugin.EnumerateSymbolLib( libNames, dataFile( "mounting_holes.SchLib" ) );

    std::set<wxString> libSymbolNames( libNames.begin(), libNames.end() );
    BOOST_REQUIRE( libSymbolNames.count( wxT( "MH M3" ) ) );

    std::vector<SCH_SYMBOL*> fromMountingHoles;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
    {
        SCH_SYMBOL* sym = static_cast<SCH_SYMBOL*>( item );

        if( sym->GetLibId().GetUniStringLibNickname() == wxT( "mounting_holes" ) )
            fromMountingHoles.push_back( sym );
    }

    BOOST_REQUIRE( !fromMountingHoles.empty() );

    // Every symbol drawn from the source library must name an item that actually exists there.
    for( SCH_SYMBOL* sym : fromMountingHoles )
    {
        const LIB_ID& libId = sym->GetLibId();
        BOOST_CHECK( libId.IsValid() );
        BOOST_CHECK_MESSAGE( libSymbolNames.count( libId.GetUniStringLibItemName() ),
                             "Library id '" << libId.Format().wx_str()
                                            << "' does not resolve in mounting_holes.SchLib" );
    }
}


// A sheet may not take the file of the root or of a sheet the schematic already holds, or saving
// would write one over the other
BOOST_AUTO_TEST_CASE( SheetsClaimFilesNoOtherSheetSavesTo )
{
    KI_TEST::SCOPED_TEMP_DIR directory( "altium-sheet-files" );
    const wxString           projectFile = directory.PathStr() + "/2_cubesat_bus.kicad_pro";
    BOOST_REQUIRE( wxCopyFile( KI_TEST::GetEeschemaTestDataDir() + "issue13591.kicad_pro", projectFile ) );

    SETTINGS_MANAGER settings;
    BOOST_REQUIRE( settings.LoadProject( projectFile ) );

    SCHEMATIC schematic( nullptr );
    schematic.SetProject( &settings.Prj() );
    schematic.Reset();

    auto sheetFiles = []( SCH_SHEET* aSheet )
    {
        std::set<wxString> files;

        for( SCH_ITEM* item : aSheet->GetScreen()->Items().OfType( SCH_SHEET_T ) )
            files.insert( static_cast<SCH_SHEET*>( item )->GetFileName() );

        return files;
    };

    SCH_IO_ALTIUM firstImport;
    SCH_SHEET*    root = firstImport.LoadSchematicFile( dataFile( "1_cover.SchDoc" ), &schematic );
    BOOST_REQUIRE( root );

    const std::set<wxString> hostFiles = sheetFiles( root );
    BOOST_CHECK( hostFiles.contains( wxS( "2_cubesat_bus_1.kicad_sch" ) ) );

    std::map<std::string, UTF8> properties{ { "hierarchical_sheet_load", "1" } };
    auto                        appended = std::make_unique<SCH_SHEET>( &schematic );
    appended->SetFileName( dataFile( "1_cover.SchDoc" ) );

    SCH_IO_ALTIUM secondImport;
    BOOST_REQUIRE(
            secondImport.LoadSchematicFile( dataFile( "1_cover.SchDoc" ), &schematic, appended.get(), &properties ) );

    for( const wxString& file : sheetFiles( appended.get() ) )
        BOOST_CHECK_MESSAGE( !hostFiles.contains( file ), file << " is already saved by the host" );
}


// An importer used a second time leaves the sheets of its first schematic alone
BOOST_AUTO_TEST_CASE( AltiumReusedImporterKeepsTheEarlierRoot )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* first = plugin.LoadSchematicFile( issue1214DataFile( wxT( "scope_no_port.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( first );

    const KIID firstScreen = first->GetScreen()->GetUuid();

    SCHEMATIC second( &m_settingsManager.Prj() );
    second.Reset();

    BOOST_REQUIRE( plugin.LoadSchematicFile( issue1214DataFile( wxT( "scope_second.SchDoc" ) ), &second ) );

    BOOST_REQUIRE_EQUAL( m_schematic.GetTopLevelSheets().size(), 1 );
    BOOST_REQUIRE( m_schematic.GetTopLevelSheets().front() == first );
    BOOST_REQUIRE( first->GetScreen() );
    BOOST_CHECK( first->GetScreen()->GetUuid() == firstScreen );

    second.Reset();
}


// https://gitlab.com/kicad/code/kicad/-/issues/26129
// When the library tables already hold a library of the Altium library's name (KiCad's own
// "Relay", say) that the import does not register, the imported symbols must not take that
// nickname, or updating the symbol links replaces them with that library's different parts.
BOOST_AUTO_TEST_CASE( Issue26129_ForeignLibraryNicknameIsNotTaken )
{
    // A project whose library table has a "mounting_holes" of its own
    KI_TEST::SCOPED_TEMP_DIR projectDir( "altium-foreign-library" );

    {
        wxFFileOutputStream out( projectDir.ChildPathStr( wxS( "sym-lib-table" ) ) );
        BOOST_REQUIRE( out.IsOk() );
        const char* table = "(sym_lib_table\n"
                            "  (version 7)\n"
                            "  (lib (name \"mounting_holes\") (type \"KiCad\")"
                            " (uri \"${KIPRJMOD}/other.kicad_sym\") (options \"\") (descr \"\"))\n"
                            ")\n";
        out.WriteAll( table, std::strlen( table ) );
    }

    LIBRARY_MANAGER& manager = Pgm().GetLibraryManager();
    manager.LoadProjectTables( projectDir.PathStr() );

    auto nicknamesOf = [&]( const std::map<std::string, UTF8>* aProperties )
    {
        SCHEMATIC schematic( &m_settingsManager.Prj() );
        schematic.Reset();

        SCH_IO_ALTIUM plugin;
        SCH_SHEET*    rootSheet =
                plugin.LoadSchematicFile( dataFile( "1_cover.SchDoc" ), &schematic, nullptr, aProperties );
        std::map<wxString, int> nicknames;

        if( rootSheet && rootSheet->GetScreen() )
        {
            for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
            {
                SCH_SYMBOL* sym = static_cast<SCH_SYMBOL*>( item );

                if( sym->GetLibId().GetUniStringLibItemName() == wxT( "MH M3" ) )
                {
                    nicknames[sym->GetLibId().GetUniStringLibNickname()]++;

                    // The symbol is still the one the importer drew, not left unlinked
                    BOOST_CHECK( sym->GetLibSymbolRef() );
                }
            }
        }

        schematic.Reset();
        return nicknames;
    };

    // Not registered by the import: the symbols take the project's own nickname instead
    std::map<wxString, int> standalone = nicknamesOf( nullptr );
    BOOST_CHECK( !standalone.empty() );
    BOOST_CHECK( !standalone.count( wxT( "mounting_holes" ) ) );

    for( const auto& [nickname, count] : standalone )
        BOOST_CHECK_MESSAGE( nickname.EndsWith( wxT( "-altium-import" ) ), nickname );

    // Registered by the project import, the library's own nickname is the right one
    std::map<std::string, UTF8> properties;
    properties[IMPORT_PROJ_PROPS::SOURCE_SYM_LIBS] = "mounting_holes";

    std::map<wxString, int> registered = nicknamesOf( &properties );
    BOOST_CHECK_EQUAL( registered.size(), 1 );
    BOOST_CHECK( registered.count( wxT( "mounting_holes" ) ) );

    // Leave the library tables as the other tests expect them
    manager.LoadProjectTables( m_settingsManager.Prj().GetProjectDirectory() );
}


// A project can list a source library it does not have, which is then not registered. A library of that name
// in the global table, a stock one, is not that source library, and its parts must not replace the design's.
BOOST_AUTO_TEST_CASE( AltiumMissingSourceLibraryDoesNotTakeAStockName )
{
    LIBRARY_MANAGER& manager = Pgm().GetLibraryManager();
    manager.LoadGlobalTables( { LIBRARY_TABLE_TYPE::SYMBOL } );

    std::optional<LIBRARY_TABLE*> global = manager.Table( LIBRARY_TABLE_TYPE::SYMBOL, LIBRARY_TABLE_SCOPE::GLOBAL );
    BOOST_REQUIRE( global );

    LIBRARY_TABLE_ROW& row = ( *global )->InsertRow();
    row.SetNickname( wxS( "mounting_holes" ) );
    row.SetType( wxS( "KiCad" ) );
    row.SetURI( wxS( "${KIPRJMOD}/stock.kicad_sym" ) );

    std::map<std::string, UTF8> properties;
    properties[IMPORT_PROJ_PROPS::SOURCE_SYM_LIBS] = "mounting_holes";

    SCH_IO_ALTIUM plugin;
    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( dataFile( "1_cover.SchDoc" ), &m_schematic, nullptr, &properties );

    int holes = 0;

    if( rootSheet && rootSheet->GetScreen() )
    {
        for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->GetLibId().GetUniStringLibItemName() == wxT( "MH M3" ) )
            {
                BOOST_CHECK( symbol->GetLibId().GetUniStringLibNickname().EndsWith( wxT( "-altium-import" ) ) );
                holes++;
            }
        }
    }

    ( *global )->Rows().pop_back();

    BOOST_CHECK_GT( holes, 0 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/24861
BOOST_AUTO_TEST_CASE( Issue24861_RepeatedSchematicChannels )
{
    SCH_IO_ALTIUM plugin;

    std::map<std::string, UTF8> properties;
    properties.emplace( "project_file", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.PrjPcb" ) ) ) );
    properties.emplace( "sch0", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.SchDoc" ) ) ) );
    properties.emplace( "sch1", UTF8( issue24861DataFile( wxT( "Channel.SchDoc" ) ) ) );

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( wxEmptyString, &m_schematic, nullptr, &properties );
    BOOST_REQUIRE( rootSheet );

    const std::vector<SCH_SHEET*> topLevelSheets = m_schematic.GetTopLevelSheets();
    BOOST_REQUIRE_EQUAL( topLevelSheets.size(), 1 );
    BOOST_CHECK_EQUAL( topLevelSheets.front()->GetName(), wxT( "Repeated_Schematic" ) );

    std::optional<SCH_SHEET_PATH>      topLevelPath;
    std::map<wxString, SCH_SHEET_PATH> channelPaths;

    for( const SCH_SHEET_PATH& sheetPath : m_schematic.Hierarchy() )
    {
        SCH_SHEET* sheet = sheetPath.Last();

        if( sheet && sheet->GetName() == wxT( "Repeated_Schematic" ) )
            topLevelPath = sheetPath;
        else if( sheet && sheet->GetName().StartsWith( wxT( "CH" ) ) )
            channelPaths.emplace( sheet->GetName(), sheetPath );
    }

    BOOST_REQUIRE( topLevelPath );
    BOOST_CHECK_EQUAL( topLevelPath->GetPageNumber(), wxT( "1" ) );

    BOOST_REQUIRE_EQUAL( channelPaths.size(), 3 );
    BOOST_CHECK_EQUAL( channelPaths.at( wxT( "CH1" ) ).GetPageNumber(), wxT( "2" ) );
    BOOST_CHECK_EQUAL( channelPaths.at( wxT( "CH2" ) ).GetPageNumber(), wxT( "3" ) );
    BOOST_CHECK_EQUAL( channelPaths.at( wxT( "CH3" ) ).GetPageNumber(), wxT( "4" ) );

    std::set<wxString> ledReferences;
    std::set<wxString> resistorReferences;

    for( const auto& [channelName, sheetPath] : channelPaths )
    {
        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
            wxString    ref = symbol->GetRef( &sheetPath );

            if( ref.StartsWith( wxT( "LED" ) ) )
                ledReferences.insert( ref );
            else if( ref.StartsWith( wxT( "R" ) ) )
                resistorReferences.insert( ref );
        }
    }

    BOOST_CHECK( ledReferences == std::set<wxString>( { wxT( "LED1_CH1" ), wxT( "LED1_CH2" ), wxT( "LED1_CH3" ) } ) );
    BOOST_CHECK( resistorReferences == std::set<wxString>( { wxT( "R1_CH1" ), wxT( "R1_CH2" ), wxT( "R1_CH3" ) } ) );

    // The channel names are suffixes, so every channel keeps the base the annotator shares
    BOOST_CHECK( m_schematic.Settings().m_AnnotateReusedSheetSuffixes );

    for( const auto& [channelName, sheetPath] : channelPaths )
    {
        BOOST_CHECK_EQUAL( m_schematic.GetRefSuffix( sheetPath ), wxT( "_" ) + channelName );

        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( !symbol->GetRef( &sheetPath ).StartsWith( wxT( "#" ) ) )
                BOOST_CHECK( !symbol->GetBaseRef( &sheetPath ).Contains( wxT( "_CH" ) ) );
        }
    }
}


// Repeated channels save one file, so they must share one screen and the top-level sheet uuid must
// match its file uuid or the per-channel references are dropped when the project is reloaded
BOOST_AUTO_TEST_CASE( RepeatedChannelsShareOneSavedScreen )
{
    SCH_IO_ALTIUM plugin;

    std::map<std::string, UTF8> properties;
    properties.emplace( "project_file", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.PrjPcb" ) ) ) );
    properties.emplace( "sch0", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.SchDoc" ) ) ) );
    properties.emplace( "sch1", UTF8( issue24861DataFile( wxT( "Channel.SchDoc" ) ) ) );

    BOOST_REQUIRE( plugin.LoadSchematicFile( wxEmptyString, &m_schematic, nullptr, &properties ) );

    const std::vector<SCH_SHEET*> topLevelSheets = m_schematic.GetTopLevelSheets();
    BOOST_REQUIRE_EQUAL( topLevelSheets.size(), 1 );
    BOOST_CHECK( topLevelSheets.front()->m_Uuid == topLevelSheets.front()->GetScreen()->GetUuid() );

    std::set<SCH_SCREEN*> channelScreens;

    for( const SCH_SHEET_PATH& sheetPath : m_schematic.Hierarchy() )
    {
        if( sheetPath.Last()->GetName().StartsWith( wxT( "CH" ) ) )
            channelScreens.insert( sheetPath.LastScreen() );
    }

    BOOST_CHECK_EQUAL( channelScreens.size(), 1 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/22908
// Only the 34 Generic No ERC crosses are no-connects, the four Specific No ERC checkboxes are not
BOOST_AUTO_TEST_CASE( Issue22908_SpecificNoErcIsNotNoConnect )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( issue22908DataFile( wxT( "3_mpcie.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    // Altium places these in 10 mil units with the Y axis flipped about the page bottom
    static const std::vector<VECTOR2I> crosses = {
        { 360, 500 }, { 360, 540 }, { 360, 610 }, { 360, 600 },  { 360, 620 }, { 360, 530 }, { 360, 460 },
        { 360, 450 }, { 170, 550 }, { 170, 540 }, { 170, 520 },  { 170, 510 }, { 170, 610 }, { 170, 590 },
        { 170, 580 }, { 880, 500 }, { 880, 540 }, { 880, 610 },  { 880, 600 }, { 880, 620 }, { 880, 530 },
        { 880, 460 }, { 880, 450 }, { 690, 550 }, { 690, 540 },  { 690, 520 }, { 690, 510 }, { 690, 610 },
        { 690, 590 }, { 690, 580 }, { 480, 650 }, { 1000, 650 }, { 290, 340 }, { 810, 340 }
    };

    const int gridPitch = m_schematic.Settings().m_ConnectionGridSize;
    const int pageHeight = screen->GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
    const int flipY = ( pageHeight / gridPitch ) * gridPitch;

    std::set<std::pair<int, int>> expected;

    for( const VECTOR2I& cross : crosses )
        expected.emplace( schIUScale.MilsToIU( cross.x * 10 ), flipY - schIUScale.MilsToIU( cross.y * 10 ) );

    std::set<std::pair<int, int>> actual;

    size_t actualCount = 0;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_NO_CONNECT_T ) )
    {
        ++actualCount;
        actual.emplace( item->GetPosition().x, item->GetPosition().y );
    }

    BOOST_CHECK_EQUAL( actualCount, crosses.size() );
    BOOST_CHECK( actual == expected );
}


// Support ticket #1303: an OrCad-derived Altium sheet symbol references several source files
// through a single semicolon-separated filename ("pagea.SchDoc;pageb.SchDoc"), the two pages of one
// multi-page block. The pages cross-reference each other (and one references itself). Every page
// must be merged into the one sub-sheet screen, and the cyclic cross-references must not create a
// recursive hierarchy that trips SCH_SHEET_LIST::BuildSheetList.
BOOST_AUTO_TEST_CASE( Ticket1303_MultiPageBlock )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( ticket1303DataFile( wxT( "overview.SchDoc" ) ), &m_schematic, nullptr, nullptr );
    BOOST_REQUIRE( rootSheet );
    BOOST_REQUIRE( rootSheet->GetScreen() );

    // Walking the hierarchy must not trip the recursion guard in SCH_SHEET_LIST::BuildSheetList.
    // Before the fix this raised a wxASSERT (the pages resolved to sub-sheets whose remapped
    // filenames collided in the ancestry).
    SCH_SHEET_LIST hierarchy = m_schematic.Hierarchy();

    // Both pages of the block land in a single merged sub-sheet screen; a regression drops one (or
    // both), leaving the sheet empty. The screen also holds no residual sub-sheet symbols, since the
    // cross-page references were pruned rather than descended into.
    bool foundMergedScreen = false;

    for( const SCH_SHEET_PATH& sheetPath : hierarchy )
    {
        SCH_SCREEN* screen = sheetPath.LastScreen();

        if( !screen || screen == rootSheet->GetScreen() )
            continue;

        std::optional<VECTOR2I> posA;
        std::optional<VECTOR2I> posB;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
        {
            SCH_LABEL* label = static_cast<SCH_LABEL*>( item );

            if( label->GetText() == wxT( "ONLY_A" ) )
                posA = label->GetPosition();
            else if( label->GetText() == wxT( "ONLY_B" ) )
                posB = label->GetPosition();
        }

        if( !posA || !posB )
            continue;

        foundMergedScreen = true;

        // The cross-page references were pruned, not descended into: the merged screen holds no
        // residual sub-sheet symbols.
        int subSheetCount = 0;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            (void) item;
            subSheetCount++;
        }

        BOOST_CHECK_EQUAL( subSheetCount, 0 );

        // Page B is tiled below page A rather than superimposed, even though both labels sit at the
        // same coordinates in their source files.
        BOOST_CHECK_MESSAGE( *posA != *posB, "Merged pages must be tiled, not overlapping" );

        // The pruned cross-reference sheet's pin was converted to a hierarchical label so the wire
        // that terminated on it still connects by name.
        bool foundSigLabel = false;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_HIER_LABEL_T ) )
        {
            if( static_cast<SCH_HIERLABEL*>( item )->GetText() == wxT( "SIG" ) )
                foundSigLabel = true;
        }

        BOOST_CHECK_MESSAGE( foundSigLabel, "Pruned sheet pin must survive as a hierarchical label" );
    }

    BOOST_CHECK_MESSAGE( foundMergedScreen, "Both pages of the multi-file sheet symbol must load into one screen" );
}


// https://gitlab.com/kicad/code/kicad/-/issues/24843
// Altium encodes symbol rotation as quarter turns that map one-for-one onto KiCad's
// SYM_ORIENT_* angles. The importer must store the same angle Altium shows so a later
// "Update Symbols from Library" against a canonical upright symbol does not rotate the
// placement. The reference symbols below are non-mirrored so the stored angle reads back
// directly, without GetOrientation()'s mirror normalization.
BOOST_AUTO_TEST_CASE( Issue24843_SymbolOrientationMatchesAltium )
{
    SCH_IO_ALTIUM plugin;

    // The source embeds images by absolute Windows paths that cannot resolve here
    plugin.SetReporter( &NULL_REPORTER::GetInstance() );

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( eDPAdapterDataFile( "power.SchDoc" ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    m_schematic.RefreshHierarchy();

    // Reference designator -> Altium orientation angle read straight from the source records.
    const std::map<wxString, SYMBOL_ORIENTATION_PROP> expected = {
        { wxT( "L10P" ), SYMBOL_ORIENTATION_PROP::SYMBOL_ANGLE_0 },   // Altium ORIENTATION 0
        { wxT( "C10P" ), SYMBOL_ORIENTATION_PROP::SYMBOL_ANGLE_90 },  // Altium ORIENTATION 1
        { wxT( "R10P" ), SYMBOL_ORIENTATION_PROP::SYMBOL_ANGLE_180 }, // Altium ORIENTATION 2
        { wxT( "C13P" ), SYMBOL_ORIENTATION_PROP::SYMBOL_ANGLE_270 }, // Altium ORIENTATION 3
    };

    std::map<wxString, SYMBOL_ORIENTATION_PROP> actual;

    for( const SCH_SHEET_PATH& sheetPath : m_schematic.Hierarchy() )
    {
        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
            wxString    ref = symbol->GetRef( &sheetPath );

            if( expected.count( ref ) )
                actual[ref] = symbol->GetOrientationProp();
        }
    }

    for( const auto& [ref, angle] : expected )
    {
        BOOST_REQUIRE_MESSAGE( actual.count( ref ), "Symbol '" << ref << "' not found on import" );
        BOOST_CHECK_MESSAGE( actual.at( ref ) == angle, "Symbol '" << ref << "' imported with orientation "
                                                                   << actual.at( ref ) << ", expected " << angle );
    }
}


// https://gitlab.com/kicad/code/kicad/-/issues/16903
// Every connectable coordinate in this design sits on a 50 mil grid in Altium's own frame, so the
// importer's Y flip must preserve that grid phase rather than shift the sheet off grid.
BOOST_AUTO_TEST_CASE( Issue16903_ImportKeepsGeometryOnGrid )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue16903DataFile( wxT( "hierarchical_schematic_top.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    m_schematic.RefreshHierarchy();

    ERC_TESTER tester( &m_schematic );
    BOOST_CHECK_EQUAL( tester.TestOffGridEndpoints(), 0 );
}


// https://github.com/reckless-technology/kictium/issues/19
// A sheet is parsed on a path of its own and becomes a sub-sheet afterwards, so a symbol on it must be
// given its instance on the path it ends up on. Otherwise the symbol reads as unannotated there, and
// the automatic net names of its pins are built from its UUID, which differs on every import.
static void checkEverySymbolHasInstanceOnItsPath( SCHEMATIC& aSchematic, size_t aMinimumSubSheetSymbols )
{
    size_t symbolsOnSubSheets = 0;

    for( const SCH_SHEET_PATH& sheetPath : aSchematic.Hierarchy() )
    {
        SCH_SCREEN* screen = sheetPath.LastScreen();
        BOOST_REQUIRE( screen );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL*         symbol = static_cast<SCH_SYMBOL*>( item );
            SCH_SYMBOL_INSTANCE instance;

            BOOST_CHECK_MESSAGE( symbol->GetInstance( instance, sheetPath.Path() ),
                                 "symbol " << symbol->GetField( FIELD_T::REFERENCE )->GetText()
                                           << " has no instance on " << sheetPath.PathHumanReadable() );

            const wxString reference = symbol->GetRef( &sheetPath );

            if( !reference.StartsWith( wxT( "#" ) ) )
            {
                BOOST_CHECK_MESSAGE( !reference.IsEmpty() && !reference.EndsWith( wxT( "?" ) ),
                                     "symbol reads as unannotated '" << reference << "' on "
                                                                     << sheetPath.PathHumanReadable() );
            }

            if( sheetPath.size() > 1 )
                symbolsOnSubSheets++;
        }
    }

    BOOST_CHECK_GE( symbolsOnSubSheets, aMinimumSubSheetSymbols );
}


BOOST_AUTO_TEST_CASE( SymbolsHaveInstancesOnSubSheets )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue16903DataFile( wxT( "hierarchical_schematic_top.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    m_schematic.RefreshHierarchy();

    checkEverySymbolHasInstanceOnItsPath( m_schematic, 1 );
}


// Each of the top sheet's three sheet symbols names a file of its own, so no sub-sheet is repeated
// and none is handled as a reused sheet. Sub-sheets listed before the sheet that shows them are
// parsed on their own first, as a project's documents are.
BOOST_AUTO_TEST_CASE( SymbolsHaveInstancesOnUniqueSubSheets )
{
    SCH_IO_ALTIUM plugin;

    std::map<std::string, UTF8> properties;
    properties.emplace( "project_file", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.PrjPcb" ) ) ) );
    properties.emplace( "sch0", UTF8( issue19DataFile( wxT( "sub_sheet.SchDoc" ) ) ) );
    properties.emplace( "sch1", UTF8( issue19DataFile( wxT( "sub_shee2.SchDoc" ) ) ) );
    properties.emplace( "sch2", UTF8( issue19DataFile( wxT( "sub_shee3.SchDoc" ) ) ) );
    properties.emplace( "sch3", UTF8( issue19DataFile( wxT( "top.SchDoc" ) ) ) );

    BOOST_REQUIRE( plugin.LoadSchematicFile( wxEmptyString, &m_schematic, nullptr, &properties ) );

    checkEverySymbolHasInstanceOnItsPath( m_schematic, 3 );
}


BOOST_AUTO_TEST_CASE( SymbolsHaveInstancesOnProjectSheets )
{
    SCH_IO_ALTIUM plugin;

    std::map<std::string, UTF8> properties;
    properties.emplace( "project_file", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.PrjPcb" ) ) ) );
    properties.emplace( "sch0", UTF8( issue24861DataFile( wxT( "Repeated_Schematic.SchDoc" ) ) ) );
    properties.emplace( "sch1", UTF8( issue24861DataFile( wxT( "Channel.SchDoc" ) ) ) );

    BOOST_REQUIRE( plugin.LoadSchematicFile( wxEmptyString, &m_schematic, nullptr, &properties ) );

    checkEverySymbolHasInstanceOnItsPath( m_schematic, 1 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/26127
// Every text takes its face, style and size from the sheet's font table: free text, net labels,
// ports, power ports and symbol fields alike. Altium draws a font of N points with its ascent
// plus descent N * 10 mil tall, so an outline font's KiCad size comes from the font's own
// metrics. A text naming no font uses font 1.
BOOST_AUTO_TEST_CASE( Issue26127_AltiumFonts )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( issue26127DataFile( wxT( "fonts.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    m_schematic.RefreshHierarchy();
    // Hierarchy() returns a list by value: copy the path so it outlives the temporary list
    const SCH_SHEET_PATH sheetPath = m_schematic.Hierarchy().front();

    struct ALTIUM_FONT
    {
        wxString name;
        int      points;
        bool     bold;
        bool     italic;
    };

    // The sheet's font table
    const std::map<int, ALTIUM_FONT> fonts = {
        { 1, { wxT( "Times New Roman" ), 10, false, false } },
        { 2, { wxT( "Arial" ), 12, true, false } },
        { 3, { wxT( "Courier New" ), 8, false, true } },
    };

    std::vector<std::pair<EDA_TEXT*, int>> texts;

    for( SCH_ITEM* item : screen->Items() )
    {
        switch( item->Type() )
        {
        case SCH_TEXT_T: texts.emplace_back( static_cast<SCH_TEXT*>( item ), 2 ); break;
        case SCH_LABEL_T: texts.emplace_back( static_cast<SCH_LABEL*>( item ), 3 ); break;
        case SCH_HIER_LABEL_T: texts.emplace_back( static_cast<SCH_HIERLABEL*>( item ), 3 ); break;
        case SCH_GLOBAL_LABEL_T: texts.emplace_back( static_cast<SCH_GLOBALLABEL*>( item ), 3 ); break;

        case SCH_SYMBOL_T:
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() )
            {
                texts.emplace_back( symbol->GetField( FIELD_T::VALUE ), 2 );
            }
            else
            {
                BOOST_CHECK_EQUAL( symbol->GetRef( &sheetPath ), wxT( "R1" ) );
                texts.emplace_back( symbol->GetField( FIELD_T::REFERENCE ), 3 );
                texts.emplace_back( symbol->GetField( FIELD_T::VALUE ), 2 );
                texts.emplace_back( symbol->GetField( wxT( "ALTIUM_VALUE" ) ), 1 );
            }

            break;
        }

        default: break;
        }
    }

    // free text, net label, port, power port name and three fields
    BOOST_REQUIRE_EQUAL( texts.size(), 7 );

    for( const auto& [text, fontId] : texts )
    {
        BOOST_REQUIRE( text );

        const ALTIUM_FONT& font = fonts.at( fontId );

        BOOST_TEST_CONTEXT( text->GetText() )
        {
            BOOST_CHECK_EQUAL( text->GetFontName(), font.name );
            BOOST_CHECK_EQUAL( text->IsBold(), font.bold );
            BOOST_CHECK_EQUAL( text->IsItalic(), font.italic );

            const int cell = schIUScale.MilsToIU( font.points * 10 );
            int       size = cell / 2;

            KIFONT::FONT* kifont = KIFONT::FONT::GetFont( font.name, font.bold, font.italic );

            if( kifont && kifont->IsOutline() )
                size = KiROUND( static_cast<KIFONT::OUTLINE_FONT*>( kifont )->GetTextSizeForAscentPlusDescent( cell ) );

            BOOST_CHECK_EQUAL( text->GetTextHeight(), size );
            BOOST_CHECK_EQUAL( text->GetTextWidth(), size );
        }
    }
}


// https://gitlab.com/kicad/code/kicad/-/issues/26126
// Altium gives a field's text orientation and justification in page coordinates. KiCad stores them
// relative to the symbol and displays them through its rotation and mirroring, so the importer
// must store the values that display as Altium's. Each of the eight symbols in this sheet has one
// of the four rotations, mirrored or not, and three fields whose text orientations and
// justifications between them cover every value. Text Altium turns upside down is drawn upright
// in the same place, so its justification is reversed both ways.
BOOST_AUTO_TEST_CASE( Issue26126_FieldJustification )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue26126DataFile( wxT( "field_justification.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    struct DISPLAYED
    {
        EDA_ANGLE         angle;
        GR_TEXT_H_ALIGN_T hJustify;
        GR_TEXT_V_ALIGN_T vJustify;
    };

    // Altium text orientation (quarter turns) and justification (0 = bottom left ... 8 = top right)
    auto altiumDisplay = []( int aOrientation, int aJustification ) -> DISPLAYED
    {
        static const GR_TEXT_H_ALIGN_T h[] = { GR_TEXT_H_ALIGN_LEFT, GR_TEXT_H_ALIGN_CENTER, GR_TEXT_H_ALIGN_RIGHT };
        static const GR_TEXT_V_ALIGN_T v[] = { GR_TEXT_V_ALIGN_BOTTOM, GR_TEXT_V_ALIGN_CENTER, GR_TEXT_V_ALIGN_TOP };

        DISPLAYED shown{ aOrientation % 2 ? ANGLE_VERTICAL : ANGLE_HORIZONTAL, h[aJustification % 3],
                         v[aJustification / 3] };

        if( aOrientation >= 2 )
        {
            shown.hJustify = h[2 - aJustification % 3];
            shown.vJustify = v[2 - aJustification / 3];
        }

        return shown;
    };

    m_schematic.RefreshHierarchy();
    // Hierarchy() returns a list by value: copy the path so it outlives the temporary list
    const SCH_SHEET_PATH sheetPath = m_schematic.Hierarchy().front();

    int checked = 0;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
    {
        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );
        wxString    ref = symbol->GetRef( &sheetPath );
        long        number = 0;

        BOOST_REQUIRE( ref.Mid( 2 ).ToLong( &number ) );

        // Symbol RV(k + 1) has rotation k % 4 and is mirrored when k >= 4. Its field i (0 the
        // reference, 1 the value, 2 FUNCTION) has text orientation (k + i) % 4 and justification
        // (3k + 4i) % 9.
        const int k = static_cast<int>( number ) - 1;

        const std::vector<std::pair<SCH_FIELD*, int>> fields = {
            { symbol->GetField( FIELD_T::REFERENCE ), 0 },
            { symbol->GetField( FIELD_T::VALUE ), 1 },
            { symbol->GetField( wxT( "FUNCTION" ) ), 2 },
        };

        for( const auto& [field, i] : fields )
        {
            BOOST_REQUIRE( field );

            const DISPLAYED expected = altiumDisplay( ( k + i ) % 4, ( 3 * k + 4 * i ) % 9 );

            BOOST_TEST_CONTEXT( ref << " field " << i )
            {
                BOOST_CHECK( field->GetDrawRotation() == expected.angle );
                BOOST_CHECK_EQUAL( field->GetEffectiveHorizJustify(), expected.hJustify );
                BOOST_CHECK_EQUAL( field->GetEffectiveVertJustify(), expected.vJustify );
            }

            checked++;
        }
    }

    BOOST_CHECK_EQUAL( checked, 24 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/26009
// An Altium Parameter Set whose ClassName parameter names a net class assigns that class to the
// net it sits on. Each becomes a net class flag with a Netclass field, pointing the way Altium's
// flag points, and the class is added to the project, inheriting the Default class. A set
// without a ClassName is left out.
BOOST_AUTO_TEST_CASE( Issue26009_ParameterSetsAsNetClassFlags )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue26009DataFile( wxT( "parameter_sets.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    // Altium places items in 10 mil units with the Y axis flipped about the page bottom
    const int gridPitch = m_schematic.Settings().m_ConnectionGridSize;
    const int pageHeight = screen->GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
    const int flipY = ( pageHeight / gridPitch ) * gridPitch;

    auto altiumPoint = [&]( int aX, int aY )
    {
        return VECTOR2I( schIUScale.MilsToIU( aX * 10 ), flipY - schIUScale.MilsToIU( aY * 10 ) );
    };

    struct EXPECTED
    {
        VECTOR2I   position;
        SPIN_STYLE spin;
        VECTOR2I   textPosition;
    };

    // Texts are drawn in the sheet's system font, 10 point Times New Roman, and moved off Altium's
    // anchor so their glyphs land where Altium draws them (see AltiumTextPlacement)
    auto placed = []( const VECTOR2I& aAnchor, bool aField, int aVertical ) -> VECTOR2I
    {
        KIFONT::FONT* font = KIFONT::FONT::GetFont( wxT( "Times New Roman" ), false, false );

        if( !font || !font->IsOutline() )
            return aAnchor;

        double ascent = 0.0;
        double descent = 0.0;
        static_cast<KIFONT::OUTLINE_FONT*>( font )->GetAscentAndDescent( ascent, descent );

        const double cell = schIUScale.MilsToIU( 100 );
        const double em = cell / ( ascent + descent );
        const double size = em / 1.4;
        const double faceHeight = 1.4 * ( ascent + descent );
        const double edge[3] = { -0.17, 0.415, 1.0 };
        const double beta = aField ? 0.415 + 0.33 * faceHeight * ( aVertical - 1 )
                                   : edge[aVertical] - 0.4 * ( faceHeight - 1.0 ) - schIUScale.mmToIU( 0.25 ) / size;
        const double up = em * descent - cell * aVertical / 2.0 + beta * size;

        return VECTOR2I( aAnchor.x, KiROUND( aAnchor.y - up ) );
    };

    // The flag on the upper wire points up (Altium orientation 1), its text bottom centre above
    // it; the other points right (0), its text centre left beside it
    std::map<wxString, EXPECTED> expected = {
        { wxT( "HT" ), { altiumPoint( 200, 400 ), SPIN_STYLE::RIGHT, placed( altiumPoint( 200, 420 ), true, 0 ) } },
        { wxT( "H" ), { altiumPoint( 300, 200 ), SPIN_STYLE::UP, placed( altiumPoint( 320, 200 ), true, 1 ) } },
    };

    std::map<wxString, SCH_DIRECTIVE_LABEL*> flags;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_DIRECTIVE_LABEL_T ) )
    {
        SCH_DIRECTIVE_LABEL* flag = static_cast<SCH_DIRECTIVE_LABEL*>( item );

        for( SCH_FIELD& field : flag->GetFields() )
        {
            if( field.GetUntranslatedName() == wxT( "Netclass" ) )
            {
                flags[field.GetText()] = flag;

                BOOST_TEST_CONTEXT( field.GetText() )
                {
                    BOOST_REQUIRE( expected.count( field.GetText() ) );
                    BOOST_CHECK( field.IsVisible() );
                    BOOST_CHECK_EQUAL( field.GetPosition(), expected[field.GetText()].textPosition );
                }
            }
        }
    }

    BOOST_REQUIRE_EQUAL( flags.size(), expected.size() );

    // Altium's circle holding an "i", drawn at the end of each flag's stem
    std::set<std::pair<int, int>> circles;
    std::set<std::pair<int, int>> infos;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SHAPE_T ) )
    {
        SCH_SHAPE* shape = static_cast<SCH_SHAPE*>( item );

        if( shape->GetShape() == SHAPE_T::CIRCLE )
        {
            BOOST_CHECK_EQUAL( shape->GetRadius(), schIUScale.MilsToIU( 60 ) );
            circles.emplace( shape->GetCenter().x, shape->GetCenter().y );
        }
    }

    for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXT_T ) )
    {
        if( static_cast<SCH_TEXT*>( item )->GetText() == wxT( "i" ) )
            infos.emplace( item->GetPosition().x, item->GetPosition().y );
    }

    const VECTOR2I                      htCenter = altiumPoint( 200, 412 );
    const VECTOR2I                      hCenter = altiumPoint( 312, 200 );
    const std::set<std::pair<int, int>> centers = { { htCenter.x, htCenter.y }, { hCenter.x, hCenter.y } };

    BOOST_CHECK( circles == centers );

    // The "i" is centred in its circle, placed as free text
    const VECTOR2I htInfo = placed( htCenter, false, 1 );
    const VECTOR2I hInfo = placed( hCenter, false, 1 );

    const std::set<std::pair<int, int>> infoPositions = { { htInfo.x, htInfo.y }, { hInfo.x, hInfo.y } };

    BOOST_CHECK( infos == infoPositions );

    for( const auto& [name, want] : expected )
    {
        BOOST_TEST_CONTEXT( name )
        {
            BOOST_CHECK_EQUAL( flags[name]->GetPosition(), want.position );
            BOOST_CHECK( flags[name]->GetSpinStyle() == want.spin );
            BOOST_CHECK( flags[name]->GetShape() == LABEL_FLAG_SHAPE::F_ROUND );
            BOOST_CHECK_EQUAL( flags[name]->GetPinLength(), schIUScale.MilsToIU( 60 ) );
        }
    }

    // The classes are added to the project, taking the Default class's settings until the board
    // or its rules give them their own
    std::shared_ptr<NET_SETTINGS>& netSettings = m_schematic.Project().GetProjectFile().NetSettings();

    for( const wxString& name : { wxT( "H" ), wxT( "HT" ) } )
    {
        BOOST_TEST_CONTEXT( name )
        {
            BOOST_REQUIRE( netSettings->HasNetclass( name ) );

            std::shared_ptr<NETCLASS> netclass = netSettings->GetNetclasses().at( name );
            BOOST_CHECK( !netclass->HasClearance() );
            BOOST_CHECK( !netclass->HasWireWidth() );
            BOOST_CHECK( !netclass->HasTrackWidth() );
        }
    }

    BOOST_CHECK_EQUAL( netSettings->GetNetclasses().size(), 2 );
}


// Altium anchors a text at a corner, edge or centre of the cell from the font's descender line to
// its ascender line. KiCad draws the baseline a distance from its anchor that depends on the kind
// of text, its vertical justification and the face's height (measured on plotted KiCad text).
// The importer must move each anchor so the glyphs land where Altium draws them, draw upside
// down text upright in the same cell, and turn a right-justified net label to read towards its
// anchor.
BOOST_AUTO_TEST_CASE( AltiumTextPlacement )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( textPlacementDataFile( wxT( "placement.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    const int gridPitch = m_schematic.Settings().m_ConnectionGridSize;
    const int pageHeight = screen->GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
    const int flipY = ( pageHeight / gridPitch ) * gridPitch;

    auto altiumPoint = [&]( int aX, int aY )
    {
        return VECTOR2D( schIUScale.MilsToIU( aX * 10 ), flipY - schIUScale.MilsToIU( aY * 10 ) );
    };

    // The rule, restated: how far the baseline sits above Altium's anchor and below KiCad's
    auto expectedAnchor = []( bool aField, const VECTOR2D& aAltiumAnchor, const wxString& aFace, int aPoints,
                              int aVertical, bool aReadsUp ) -> VECTOR2I
    {
        KIFONT::FONT* font = KIFONT::FONT::GetFont( aFace, false, false );
        BOOST_REQUIRE( font && font->IsOutline() );

        double ascent = 0.0;
        double descent = 0.0;
        static_cast<KIFONT::OUTLINE_FONT*>( font )->GetAscentAndDescent( ascent, descent );

        const double cell = schIUScale.MilsToIU( aPoints * 10 );
        const double em = cell / ( ascent + descent );
        const double size = em / 1.4;
        const double faceHeight = 1.4 * ( ascent + descent );
        const double baselineUp = em * descent - cell * aVertical / 2.0;
        const double edge[3] = { -0.17, 0.415, 1.0 };
        const double beta = aField ? 0.415 + 0.33 * faceHeight * ( aVertical - 1 )
                                   : edge[aVertical] - 0.4 * ( faceHeight - 1.0 ) - schIUScale.mmToIU( 0.25 ) / size;
        const double up = baselineUp + beta * size;

        VECTOR2D anchor = aAltiumAnchor;

        if( aReadsUp )
        {
            anchor.x -= up;

            if( !aField )
            {
                anchor.x -= schIUScale.mmToIU( 0.25 );
                anchor.y += schIUScale.mmToIU( 0.25 );
            }
        }
        else
        {
            anchor.y -= up;
        }

        return VECTOR2I( KiROUND( anchor.x ), KiROUND( anchor.y ) );
    };

    std::map<wxString, SCH_TEXT*> texts;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXT_T ) )
        texts[static_cast<SCH_TEXT*>( item )->GetText()] = static_cast<SCH_TEXT*>( item );

    BOOST_REQUIRE_EQUAL( texts.size(), 4 );

    SCH_TEXT* bottomLeft = texts.at( wxT( "BOTTOM LEFT" ) );
    BOOST_CHECK_EQUAL( bottomLeft->GetPosition(),
                       expectedAnchor( false, altiumPoint( 100, 700 ), wxT( "Arial" ), 12, 0, false ) );
    BOOST_CHECK( bottomLeft->GetTextAngle() == ANGLE_HORIZONTAL );
    BOOST_CHECK_EQUAL( bottomLeft->GetHorizJustify(), GR_TEXT_H_ALIGN_LEFT );
    BOOST_CHECK_EQUAL( bottomLeft->GetVertJustify(), GR_TEXT_V_ALIGN_BOTTOM );

    SCH_TEXT* topCentreUp = texts.at( wxT( "TOP CENTRE UP" ) );
    BOOST_CHECK_EQUAL( topCentreUp->GetPosition(),
                       expectedAnchor( false, altiumPoint( 300, 700 ), wxT( "Arial" ), 12, 2, true ) );
    BOOST_CHECK( topCentreUp->GetTextAngle() == ANGLE_VERTICAL );
    BOOST_CHECK_EQUAL( topCentreUp->GetHorizJustify(), GR_TEXT_H_ALIGN_CENTER );
    BOOST_CHECK_EQUAL( topCentreUp->GetVertJustify(), GR_TEXT_V_ALIGN_TOP );

    // Altium's bottom left of upside-down text is the top right of the same cell drawn upright
    SCH_TEXT* upsideDown = texts.at( wxT( "UPSIDE DOWN" ) );
    BOOST_CHECK_EQUAL( upsideDown->GetPosition(),
                       expectedAnchor( false, altiumPoint( 500, 700 ), wxT( "Times New Roman" ), 10, 2, false ) );
    BOOST_CHECK( upsideDown->GetTextAngle() == ANGLE_HORIZONTAL );
    BOOST_CHECK_EQUAL( upsideDown->GetHorizJustify(), GR_TEXT_H_ALIGN_RIGHT );
    BOOST_CHECK_EQUAL( upsideDown->GetVertJustify(), GR_TEXT_V_ALIGN_TOP );

    // Bold Cambria Math, a face with no bold weight, is drawn in Cambria's bold, sized by Cambria
    // Math's cell and squeezed to the width of Altium's synthetic bold
    SCH_TEXT* bold = texts.at( wxT( "GAIN" ) );
    BOOST_CHECK_EQUAL( bold->GetFontName(), wxT( "Cambria" ) );
    BOOST_CHECK( bold->IsBold() );

    {
        auto outline = []( const wxString& aFace, bool aBold )
        {
            return static_cast<KIFONT::OUTLINE_FONT*>( KIFONT::FONT::GetFont( aFace, aBold, false ) );
        };

        const int    cell = schIUScale.MilsToIU( 120 );
        const int    size = KiROUND( outline( wxT( "Cambria Math" ), true )->GetTextSizeForAscentPlusDescent( cell ) );
        const double wanted = outline( wxT( "Cambria Math" ), false )->GetAdvanceInEms( wxT( "GAIN" ) ) + 0.0111 * 4;
        const double have = outline( wxT( "Cambria" ), true )->GetAdvanceInEms( wxT( "GAIN" ) );

        BOOST_CHECK_EQUAL( bold->GetTextHeight(), size );
        BOOST_CHECK_EQUAL( bold->GetTextWidth(), KiROUND( size * wanted / have ) );
    }

    // A right-justified net label reads towards its anchor, which stays on the wire
    std::vector<SCH_LABEL*> labels;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
        labels.push_back( static_cast<SCH_LABEL*>( item ) );

    BOOST_REQUIRE_EQUAL( labels.size(), 1 );
    BOOST_CHECK_EQUAL( VECTOR2D( labels.front()->GetPosition() ), altiumPoint( 300, 500 ) );
    BOOST_CHECK( labels.front()->GetSpinStyle() == SPIN_STYLE::LEFT );

    // The designator of a symbol turned a quarter turn: a field, centre left, horizontal
    std::vector<SCH_SYMBOL*> symbols;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        symbols.push_back( static_cast<SCH_SYMBOL*>( item ) );

    BOOST_REQUIRE_EQUAL( symbols.size(), 1 );

    SCH_FIELD* reference = symbols.front()->GetField( FIELD_T::REFERENCE );
    BOOST_CHECK_EQUAL( reference->GetPosition(),
                       expectedAnchor( true, altiumPoint( 630, 330 ), wxT( "Arial" ), 12, 1, false ) );
    BOOST_CHECK( reference->GetDrawRotation() == ANGLE_HORIZONTAL );
    BOOST_CHECK_EQUAL( reference->GetEffectiveHorizJustify(), GR_TEXT_H_ALIGN_LEFT );
    BOOST_CHECK_EQUAL( reference->GetEffectiveVertJustify(), GR_TEXT_V_ALIGN_CENTER );
}


// Altium draws pin names and numbers in the sheet's system font, here font 2, 12 point Arial, and
// a pin name 70 mil inside the body's edge. A pin whose name and number Altium hides keeps them
// hidden.
BOOST_AUTO_TEST_CASE( AltiumPinText )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( pinTextDataFile( wxT( "pin_text.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    std::vector<SCH_SYMBOL*> symbols;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
        symbols.push_back( static_cast<SCH_SYMBOL*>( item ) );

    BOOST_REQUIRE_EQUAL( symbols.size(), 1 );

    LIB_SYMBOL* libSymbol = symbols.front()->GetLibSymbolRef().get();
    BOOST_REQUIRE( libSymbol );
    BOOST_CHECK_EQUAL( libSymbol->GetPinNameOffset(), schIUScale.MilsToIU( 70 ) );

    int           size = schIUScale.MilsToIU( 120 ) / 2;
    KIFONT::FONT* font = KIFONT::FONT::GetFont( wxT( "Arial" ), false, false );

    if( font && font->IsOutline() )
        size = KiROUND( static_cast<KIFONT::OUTLINE_FONT*>( font )->GetTextSizeForAscentPlusDescent(
                schIUScale.MilsToIU( 120 ) ) );

    int pins = 0;

    for( SCH_PIN* pin : libSymbol->GetGraphicalPins( 0, 0 ) )
    {
        BOOST_TEST_CONTEXT( pin->GetNumber() )
        {
            if( pin->GetNumber() == wxT( "3" ) )
            {
                BOOST_CHECK_EQUAL( pin->GetNameTextSize(), 0 );
                BOOST_CHECK_EQUAL( pin->GetNumberTextSize(), 0 );
            }
            else
            {
                BOOST_CHECK_EQUAL( pin->GetNameTextSize(), size );
                BOOST_CHECK_EQUAL( pin->GetNumberTextSize(), size );
            }
        }

        pins++;
    }

    BOOST_CHECK_EQUAL( pins, 3 );
}


// A part placed in an alternate display mode, whose library part draws nothing for that part in the mode,
// is drawn in the normal mode by Altium, so its instance takes the normal body style and keeps its pins.
// One whose library part draws that part in the mode keeps the alternate body style.
BOOST_AUTO_TEST_CASE( AltiumAlternateDisplayModeWithNothingDrawn )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( displayModeDataFile( wxT( "display_mode.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    std::vector<SCH_SYMBOL*> symbols;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
        symbols.push_back( static_cast<SCH_SYMBOL*>( item ) );

    std::sort( symbols.begin(), symbols.end(),
               []( const SCH_SYMBOL* aLeft, const SCH_SYMBOL* aRight )
               {
                   return aLeft->GetPosition().x < aRight->GetPosition().x;
               } );

    BOOST_REQUIRE_EQUAL( symbols.size(), 2 );

    // unit 2 has nothing in the alternate mode
    BOOST_CHECK_EQUAL( symbols[0]->GetUnit(), 2 );
    BOOST_CHECK_EQUAL( symbols[0]->GetBodyStyle(), 1 );
    BOOST_CHECK_EQUAL( symbols[0]->GetLibSymbolRef()->GetUnitDrawItems( 2, symbols[0]->GetBodyStyle() ).size(), 1 );

    // unit 1 has a pin in it
    BOOST_CHECK_EQUAL( symbols[1]->GetUnit(), 1 );
    BOOST_CHECK_EQUAL( symbols[1]->GetBodyStyle(), 2 );
    BOOST_CHECK_EQUAL( symbols[1]->GetLibSymbolRef()->GetUnitDrawItems( 1, symbols[1]->GetBodyStyle() ).size(), 1 );
}


// The nets on an unannotated part's pins are named from its symbol's id, so two imports of one project
// must give a symbol the same id, and so the same net names, though the ids of other items are random.
BOOST_AUTO_TEST_CASE( AltiumUnannotatedSymbolNetNamesRepeat )
{
    auto netNames = [&]( SCHEMATIC& aSchematic )
    {
        SCH_IO_ALTIUM plugin;
        SCH_SHEET*    rootSheet =
                plugin.LoadSchematicFile( unannotatedDataFile( wxT( "unannotated.SchDoc" ) ), &aSchematic );
        BOOST_REQUIRE( rootSheet );

        SCH_SHEET_PATH path;
        path.push_back( rootSheet );

        std::vector<SCH_SYMBOL*> symbols;

        for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
            symbols.push_back( static_cast<SCH_SYMBOL*>( item ) );

        std::sort( symbols.begin(), symbols.end(),
                   []( const SCH_SYMBOL* aLeft, const SCH_SYMBOL* aRight )
                   {
                       return aLeft->GetPosition().x < aRight->GetPosition().x;
                   } );

        BOOST_REQUIRE_EQUAL( symbols.size(), 2 );

        std::vector<wxString> names;

        for( SCH_SYMBOL* symbol : symbols )
        {
            for( SCH_PIN* pin : symbol->GetPins( &path ) )
                names.push_back( pin->GetDefaultNetName( path ) );
        }

        return names;
    };

    std::vector<wxString> first = netNames( m_schematic );

    SCHEMATIC again( nullptr );
    again.SetProject( &m_settingsManager.Prj() );
    again.Reset();

    std::vector<wxString> second = netNames( again );

    again.Reset();

    BOOST_REQUIRE_EQUAL( first.size(), 4 );
    BOOST_CHECK( first[0].StartsWith( wxT( "Net-(R?-" ) ) );
    BOOST_CHECK_EQUAL( std::set<wxString>( first.begin(), first.end() ).size(), 4 );
    BOOST_CHECK_EQUAL_COLLECTIONS( first.begin(), first.end(), second.begin(), second.end() );
}


// A symbol's graphics keep Altium's line width (one of four: 1, 10, 30 or 50 mil), line colour
// (blue by default) and fill: a solid shape is filled with its area colour (white by default)
// unless Altium draws it transparent, and an open one is not filled.
BOOST_AUTO_TEST_CASE( AltiumSymbolGraphicsStyle )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( symbolGraphicsDataFile( wxT( "symbol_graphics.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    std::vector<SCH_SYMBOL*> symbols;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
        symbols.push_back( static_cast<SCH_SYMBOL*>( item ) );

    BOOST_REQUIRE_EQUAL( symbols.size(), 1 );
    BOOST_REQUIRE( symbols.front()->GetLibSymbolRef() );

    auto altiumColour = []( int aRed, int aGreen, int aBlue )
    {
        return COLOR4D( aRed / 255.0, aGreen / 255.0, aBlue / 255.0, 1.0 );
    };

    int rectangles = 0;

    for( SCH_ITEM& item : symbols.front()->GetLibSymbolRef()->GetDrawItems() )
    {
        if( item.Type() != SCH_SHAPE_T )
            continue;

        SCH_SHAPE& shape = static_cast<SCH_SHAPE&>( item );

        switch( shape.GetShape() )
        {
        case SHAPE_T::RECTANGLE:
            if( shape.GetStroke().GetWidth() == schIUScale.MilsToIU( 10 ) )
            {
                BOOST_CHECK_EQUAL( shape.GetStroke().GetColor(), altiumColour( 128, 0, 0 ) );
                BOOST_CHECK( shape.GetFillMode() == FILL_T::FILLED_WITH_COLOR );
                BOOST_CHECK_EQUAL( shape.GetFillColor(), altiumColour( 255, 255, 176 ) );
            }
            else
            {
                BOOST_CHECK_EQUAL( shape.GetStroke().GetWidth(), schIUScale.MilsToIU( 50 ) );
                BOOST_CHECK_EQUAL( shape.GetStroke().GetColor(), altiumColour( 0, 0, 255 ) );
                BOOST_CHECK( shape.GetFillMode() == FILL_T::FILLED_WITH_COLOR );
                BOOST_CHECK_EQUAL( shape.GetFillColor(), altiumColour( 255, 255, 255 ) );
            }

            rectangles++;
            break;

        case SHAPE_T::POLY:
            BOOST_CHECK_EQUAL( shape.GetStroke().GetWidth(), schIUScale.MilsToIU( 30 ) );
            BOOST_CHECK_EQUAL( shape.GetStroke().GetColor(), altiumColour( 0, 128, 0 ) );
            BOOST_CHECK( shape.GetFillMode() == FILL_T::NO_FILL );
            break;

        case SHAPE_T::CIRCLE:
            BOOST_CHECK_EQUAL( shape.GetStroke().GetWidth(), schIUScale.MilsToIU( 1 ) );
            BOOST_CHECK_EQUAL( shape.GetStroke().GetColor(), altiumColour( 0, 0, 255 ) );
            BOOST_CHECK( shape.GetFillMode() == FILL_T::NO_FILL );
            break;

        default: BOOST_FAIL( "unexpected shape" );
        }
    }

    BOOST_CHECK_EQUAL( rectangles, 2 );
}


// A symbol read from an Altium library takes the library's font table as a placed symbol takes
// its sheet's: here the designator is in font 2, 9 point Consolas, Altium's dark blue, bottom left
// justified at (11596.8504, 5249.6080) mil, and placed so its glyphs land where Altium draws them.
BOOST_AUTO_TEST_CASE( AltiumLibraryText )
{
    SCH_IO_ALTIUM plugin;

    std::vector<LIB_SYMBOL*> symbols;
    plugin.EnumerateSymbolLib( symbols, dataFile( "mounting_holes.SchLib" ) );

    LIB_SYMBOL* symbol = nullptr;

    for( LIB_SYMBOL* candidate : symbols )
    {
        if( candidate->GetName() == wxT( "MH M2.5 Mounting hole" ) )
            symbol = candidate;
    }

    BOOST_REQUIRE( symbol );

    SCH_FIELD& reference = symbol->GetReferenceField();
    BOOST_CHECK_EQUAL( reference.GetFontName(), wxT( "Consolas" ) );
    BOOST_CHECK_EQUAL( reference.GetTextColor(), COLOR4D( 0.0, 0.0, 128.0 / 255.0, 1.0 ) );

    KIFONT::FONT* font = KIFONT::FONT::GetFont( wxT( "Consolas" ), false, false );
    BOOST_REQUIRE( font && font->IsOutline() );

    double ascent = 0.0;
    double descent = 0.0;
    static_cast<KIFONT::OUTLINE_FONT*>( font )->GetAscentAndDescent( ascent, descent );

    const double cell = schIUScale.MilsToIU( 90 );
    const double em = cell / ( ascent + descent );
    const double size = em / 1.4;
    const double up = em * descent + ( 0.415 - 0.33 * 1.4 * ( ascent + descent ) ) * size;

    BOOST_CHECK_EQUAL( reference.GetTextHeight(), KiROUND( size ) );
    BOOST_CHECK_EQUAL( reference.GetTextPos(), VECTOR2I( KiROUND( 11596.8504 * schIUScale.IU_PER_MILS ),
                                                         KiROUND( -5249.6080 * schIUScale.IU_PER_MILS - up ) ) );
}


// https://gitlab.com/kicad/code/kicad/-/issues/26130
// Altium joins every point on a wire where three or more connections meet and draws the junction
// itself, storing none in the file. In this sheet a vertical wire is met mid-span by a resistor's
// pin, by a wire ending on it, and by two collinear wires ending on it from either side; a fourth
// wire crosses it without ending and a polyline turns a corner. The import must add the three
// junctions Altium draws, and only those, so that each joins the vertical wire's net.
BOOST_AUTO_TEST_CASE( Issue26130_AutomaticJunctions )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue26130DataFile( wxT( "auto_junctions.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    // Altium places items in 10 mil units with the Y axis flipped about the page bottom
    const int gridPitch = m_schematic.Settings().m_ConnectionGridSize;
    const int pageHeight = screen->GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
    const int flipY = ( pageHeight / gridPitch ) * gridPitch;

    auto altiumPoint = [&]( int aX, int aY )
    {
        return VECTOR2I( schIUScale.MilsToIU( aX * 10 ), flipY - schIUScale.MilsToIU( aY * 10 ) );
    };

    const VECTOR2I pinOnWire = altiumPoint( 300, 400 );
    const VECTOR2I wireOnWire = altiumPoint( 300, 300 );
    const VECTOR2I twoWiresOnWire = altiumPoint( 300, 500 );
    const VECTOR2I crossing = altiumPoint( 300, 550 );

    std::set<std::pair<int, int>> junctions;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_JUNCTION_T ) )
    {
        junctions.emplace( item->GetPosition().x, item->GetPosition().y );

        // Altium's dot is 60 mil across
        BOOST_CHECK_EQUAL( static_cast<SCH_JUNCTION*>( item )->GetDiameter(), schIUScale.MilsToIU( 60 ) );
    }

    const std::set<std::pair<int, int>> expected = { { pinOnWire.x, pinOnWire.y },
                                                     { wireOnWire.x, wireOnWire.y },
                                                     { twoWiresOnWire.x, twoWiresOnWire.y } };

    BOOST_CHECK( junctions == expected );

    m_schematic.RefreshHierarchy();

    CONNECTION_GRAPH graph;
    graph.SetSchematic( &m_schematic );
    graph.Recalculate( m_schematic.BuildSheetListSortedByPageNumbers(), true );

    SCH_ITEM* junctionAtPin = screen->GetItem( pinOnWire, 0, SCH_JUNCTION_T );
    BOOST_REQUIRE( junctionAtPin );

    CONNECTION_SUBGRAPH* netSubgraph = graph.GetSubgraphForItem( junctionAtPin );
    BOOST_REQUIRE( netSubgraph );
    const wxString netName = netSubgraph->GetNetName();

    auto netOf = [&]( SCH_ITEM* aItem ) -> wxString
    {
        CONNECTION_SUBGRAPH* subgraph = graph.GetSubgraphForItem( aItem );
        return subgraph ? subgraph->GetNetName() : wxString();
    };

    // The resistor's pin 2 ends on the vertical wire
    SCH_PIN* pin2 = nullptr;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
    {
        for( SCH_PIN* pin : static_cast<SCH_SYMBOL*>( item )->GetPins( &m_schematic.Hierarchy().front() ) )
        {
            if( pin->GetNumber() == wxT( "2" ) )
                pin2 = pin;
        }
    }

    BOOST_REQUIRE( pin2 );
    BOOST_CHECK_EQUAL( pin2->GetPosition(), pinOnWire );
    BOOST_CHECK_EQUAL( netOf( pin2 ), netName );

    // Every wire meeting the vertical wire at a junction is on its net; the crossing wire is not
    for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
    {
        SCH_LINE* line = static_cast<SCH_LINE*>( item );

        if( !line->IsWire() )
            continue;

        bool meetsJunction = false;

        for( const VECTOR2I& point : { pinOnWire, wireOnWire, twoWiresOnWire } )
        {
            if( line->IsEndPoint( point ) )
                meetsJunction = true;
        }

        if( meetsJunction )
            BOOST_CHECK_EQUAL( netOf( line ), netName );
        else if( line->GetStartPoint().y == crossing.y )
            BOOST_CHECK( netOf( line ) != netName );
    }
}


// Altium joins a sheet entry in the middle of a wire, and a bus that leaves the middle of a bus, without a
// junction of the file's own. Crossing wires, and a wire that ends on a bus, stay apart.
BOOST_AUTO_TEST_CASE( AltiumAutomaticJunctionsAtSheetEntriesAndBusTees )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( issue1214DataFile( wxT( "junctions.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    std::vector<VECTOR2I> entries;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
    {
        for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
            entries.push_back( pin->GetPosition() );
    }

    BOOST_REQUIRE_EQUAL( entries.size(), 1 );

    SCH_LINE* branch = nullptr;
    VECTOR2I  tee;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
    {
        SCH_LINE* line = static_cast<SCH_LINE*>( item );

        if( line->IsBus() && line->GetStartPoint().x == line->GetEndPoint().x )
        {
            branch = line;
            tee = line->GetStartPoint();
        }
    }

    BOOST_REQUIRE( branch );

    std::set<std::pair<int, int>> junctions;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_JUNCTION_T ) )
        junctions.emplace( item->GetPosition().x, item->GetPosition().y );

    const std::set<std::pair<int, int>> expected = { { entries[0].x, entries[0].y }, { tee.x, tee.y } };

    BOOST_CHECK( junctions == expected );

    m_schematic.RefreshHierarchy();

    CONNECTION_GRAPH graph;
    graph.SetSchematic( &m_schematic );
    graph.Recalculate( m_schematic.BuildSheetListSortedByPageNumbers(), true );

    // The sheet entry is on the wire it sits on
    const SCH_SHEET_PATH sheetPath = m_schematic.Hierarchy().front();

    for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
    {
        for( SCH_SHEET_PIN* pin : static_cast<SCH_SHEET*>( item )->GetPins() )
        {
            SCH_CONNECTION* connection = pin->Connection( &sheetPath );
            BOOST_REQUIRE( connection );
            BOOST_CHECK_EQUAL( connection->Name(), wxT( "/MID" ) );
        }
    }

    // The branch carries the bus the stem is named as
    CONNECTION_SUBGRAPH* subgraph = graph.GetSubgraphForItem( branch );
    BOOST_REQUIRE( subgraph );
    BOOST_CHECK_EQUAL( subgraph->GetNetName(), wxT( "/D[0..1]" ) );
}


// The pages of a multi-page sheet are read at the same coordinates and then placed one below another. A wire of
// a later page that would end on a wire of an earlier one must neither join it nor cut it.
BOOST_AUTO_TEST_CASE( AltiumJunctionsOfMergedPages )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( issue1214DataFile( wxT( "pages_top.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    std::vector<SCH_SHEET*> sheets;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SHEET_T ) )
        sheets.push_back( static_cast<SCH_SHEET*>( item ) );

    BOOST_REQUIRE_EQUAL( sheets.size(), 1 );

    SCH_SCREEN* screen = sheets.front()->GetScreen();
    BOOST_REQUIRE( screen );

    std::vector<VECTOR2I> sizes;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
    {
        SCH_LINE* line = static_cast<SCH_LINE*>( item );
        VECTOR2I  size = line->GetEndPoint() - line->GetStartPoint();
        sizes.emplace_back( std::abs( size.x ), std::abs( size.y ) );
    }

    std::sort( sizes.begin(), sizes.end(),
               []( const VECTOR2I& a, const VECTOR2I& b )
               {
                   return a.x < b.x;
               } );

    // Each page's one wire, whole: 2000 mil down the second page, 4000 mil across the first
    BOOST_REQUIRE_EQUAL( sizes.size(), 2 );
    BOOST_CHECK_EQUAL( sizes[0], VECTOR2I( 0, schIUScale.MilsToIU( 2000 ) ) );
    BOOST_CHECK_EQUAL( sizes[1], VECTOR2I( schIUScale.MilsToIU( 4000 ), 0 ) );

    BOOST_CHECK( screen->Items().OfType( SCH_JUNCTION_T ).empty() );
}


// https://gitlab.com/kicad/code/kicad/-/issues/26131
// This project has Altium's Automatic net identifier scope and neither sheet entries nor ports,
// so Altium connects same-named net labels on its two sheets. The four touchscreen nets are
// labelled on both and must become global labels, joining JP10C on one sheet to the connectors
// on the other. Labels used on one sheet only stay local.
BOOST_AUTO_TEST_CASE( Issue26131_NetLabelsJoinAcrossSheets )
{
    SCH_IO_ALTIUM plugin;

    std::map<std::string, UTF8> properties;
    properties.emplace( "project_file", UTF8( eDPAdapterDataFile( wxT( "eDP_adapter_dvt1.PrjPcb" ) ) ) );
    properties.emplace( "sch0", UTF8( eDPAdapterDataFile( wxT( "it6251_core.SchDoc" ) ) ) );
    properties.emplace( "sch1", UTF8( eDPAdapterDataFile( wxT( "power.SchDoc" ) ) ) );

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( wxEmptyString, &m_schematic, nullptr, &properties );
    BOOST_REQUIRE( rootSheet );

    const std::set<wxString> shared = { wxT( "LCD_XM" ), wxT( "LCD_XP" ), wxT( "LCD_YM" ), wxT( "LCD_YP" ) };

    std::map<wxString, int>                    globalLabels;
    std::set<std::pair<wxString, std::string>> globalStyles;
    std::set<std::pair<wxString, std::string>> localStyles;
    int                                        localLabels = 0;

    auto styleOf = []( const SCH_LABEL_BASE* aLabel )
    {
        wxString face = aLabel->GetFont() ? aLabel->GetFont()->GetName() : wxString();
        return std::make_pair( face, aLabel->GetTextColor().ToCSSString().ToStdString() );
    };

    for( const SCH_SHEET_PATH& sheetPath : m_schematic.Hierarchy() )
    {
        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_GLOBAL_LABEL_T ) )
        {
            globalLabels[static_cast<SCH_LABEL_BASE*>( item )->GetText()]++;
            globalStyles.insert( styleOf( static_cast<SCH_LABEL_BASE*>( item ) ) );
        }

        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_LABEL_T ) )
        {
            BOOST_CHECK( !shared.count( static_cast<SCH_LABEL_BASE*>( item )->GetText() ) );
            localStyles.insert( styleOf( static_cast<SCH_LABEL_BASE*>( item ) ) );
            localLabels++;
        }
    }

    // A label made global keeps the font and colour it had as a net label
    BOOST_REQUIRE( !globalStyles.empty() );

    for( const auto& [face, colour] : globalStyles )
    {
        BOOST_CHECK( !face.IsEmpty() );
        BOOST_CHECK( localStyles.count( { face, colour } ) );
    }

    BOOST_CHECK_EQUAL( globalLabels.size(), shared.size() );

    for( const wxString& name : shared )
        BOOST_CHECK_EQUAL( globalLabels[name], 2 );

    BOOST_CHECK_EQUAL( localLabels, 82 );

    // Global labels' frames get a tight margin, as Altium's labels sit close together
    BOOST_CHECK_EQUAL( m_schematic.Settings().m_LabelSizeRatio, 0.1 );

    // JP10C pin 52 on one sheet and C26P pin 2 on the other are both on LCD_XM
    CONNECTION_GRAPH graph;
    graph.SetSchematic( &m_schematic );
    graph.Recalculate( m_schematic.BuildSheetListSortedByPageNumbers(), true );

    std::map<wxString, wxString> pinNets;

    for( const SCH_SHEET_PATH& sheetPath : m_schematic.Hierarchy() )
    {
        for( SCH_ITEM* item : sheetPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            for( SCH_PIN* pin : symbol->GetPins( &sheetPath ) )
            {
                wxString key = symbol->GetRef( &sheetPath ) + wxT( "." ) + pin->GetNumber();

                if( CONNECTION_SUBGRAPH* subgraph = graph.GetSubgraphForItem( pin ) )
                    pinNets[key] = subgraph->GetNetName();
            }
        }
    }

    BOOST_REQUIRE( pinNets.count( wxT( "JP10C.52" ) ) );
    BOOST_REQUIRE( pinNets.count( wxT( "C26P.2" ) ) );
    BOOST_CHECK_EQUAL( pinNets[wxT( "JP10C.52" )], wxT( "LCD_XM" ) );
    BOOST_CHECK_EQUAL( pinNets[wxT( "C26P.2" )], wxT( "LCD_XM" ) );
}


// How far a net label reaches follows the project's Net Identifier Scope: Global joins same-named labels of
// different sheets always, Automatic only where no port or sheet entry joins sheets, and Flat, Hierarchical and
// Strict Hierarchical never.
BOOST_AUTO_TEST_CASE( AltiumNetIdentifierScope )
{
    KI_TEST::SCOPED_TEMP_DIR directory( "altium-net-scope" );
    const wxString           projectFile = directory.PathStr() + wxS( "/scope.PrjPcb" );

    // How many nets the two labels called SHARED, one on each sheet, make
    auto netCount = [&]( int aMode, const wxString& aFirstSheet, SCH_IO_ALTIUM* aImporter = nullptr ) -> size_t
    {
        wxFFile project( projectFile, wxS( "w" ) );
        BOOST_REQUIRE( project.Write( wxString::Format( wxS( "[Design]\nHierarchyMode=%d\n" ), aMode ) ) );
        project.Close();

        std::map<std::string, UTF8> properties;
        properties.emplace( "project_file", UTF8( projectFile ) );
        properties.emplace( "sch0", UTF8( issue1214DataFile( aFirstSheet ) ) );
        properties.emplace( "sch1", UTF8( issue1214DataFile( wxT( "scope_second.SchDoc" ) ) ) );

        SCHEMATIC schematic( &m_settingsManager.Prj() );
        schematic.Reset();

        SCH_IO_ALTIUM  ownPlugin;
        SCH_IO_ALTIUM& plugin = aImporter ? *aImporter : ownPlugin;

        BOOST_REQUIRE( plugin.LoadSchematicFile( wxEmptyString, &schematic, nullptr, &properties ) );
        schematic.RefreshHierarchy();

        CONNECTION_GRAPH graph;
        graph.SetSchematic( &schematic );
        graph.Recalculate( schematic.BuildSheetListSortedByPageNumbers(), true );

        std::set<wxString> names;
        int                pins = 0;

        for( const SCH_SHEET_PATH& path : schematic.Hierarchy() )
        {
            // A label sits where a pin ends a wire, and is no third connection, global or not
            BOOST_CHECK( path.LastScreen()->Items().OfType( SCH_JUNCTION_T ).empty() );

            for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
            {
                for( SCH_PIN* pin : static_cast<SCH_SYMBOL*>( item )->GetPins( &path ) )
                {
                    CONNECTION_SUBGRAPH* subgraph = graph.GetSubgraphForItem( pin );
                    BOOST_REQUIRE( subgraph );
                    names.insert( subgraph->GetNetName() );
                    pins++;
                }
            }
        }

        BOOST_CHECK_EQUAL( pins, 2 );
        schematic.Reset();
        return names.size();
    };

    const wxString withPort = wxT( "scope_with_port.SchDoc" );
    const wxString noPort = wxT( "scope_no_port.SchDoc" );

    BOOST_CHECK_EQUAL( netCount( 0, withPort ), 2 );
    BOOST_CHECK_EQUAL( netCount( 1, withPort ), 2 );
    BOOST_CHECK_EQUAL( netCount( 2, withPort ), 2 );
    BOOST_CHECK_EQUAL( netCount( 3, withPort ), 1 );
    BOOST_CHECK_EQUAL( netCount( 4, withPort ), 2 );

    BOOST_CHECK_EQUAL( netCount( 0, noPort ), 1 );
    BOOST_CHECK_EQUAL( netCount( 1, noPort ), 2 );
    BOOST_CHECK_EQUAL( netCount( 2, noPort ), 2 );
    BOOST_CHECK_EQUAL( netCount( 3, noPort ), 1 );
    BOOST_CHECK_EQUAL( netCount( 4, noPort ), 2 );

    // One importer for two projects: the first one's port does not count for the second
    SCH_IO_ALTIUM reused;
    BOOST_CHECK_EQUAL( netCount( 0, withPort, &reused ), 2 );
    BOOST_CHECK_EQUAL( netCount( 0, noPort, &reused ), 1 );
}


// An Altium sheet written record by record, for projects the test data does not hold. Coordinates are in 10 mil units
class ALTIUM_TEXT_SHEET
{
public:
    ALTIUM_TEXT_SHEET()
    {
        add( wxS( "|RECORD=31|FONTIDCOUNT=1|SIZE1=10|FONTNAME1=Times New Roman|USECUSTOMSHEET=T|CUSTOMX=1000"
                  "|CUSTOMY=800|SHEETSTYLE=0|SYSTEMFONT=1" ) );
    }

    /// A one pin part whose pin connects at aX, aY
    void Part( const wxString& aReference, int aX, int aY )
    {
        const int owner = add( wxString::Format( wxS( "|RECORD=1|LIBREFERENCE=Resistor|PARTCOUNT=2|DISPLAYMODECOUNT=1"
                                                      "|CURRENTPARTID=1|LOCATION.X=%d|LOCATION.Y=%d|ORIENTATION=0" ),
                                                 aX + 50, aY ) );

        m_lastPart = owner;

        add( wxString::Format( wxS( "|RECORD=2|OWNERINDEX=%d|OWNERPARTID=1|NAME=1|DESIGNATOR=1|ELECTRICAL=4"
                                    "|PINCONGLOMERATE=58|PINLENGTH=20|LOCATION.X=%d|LOCATION.Y=%d" ),
                               owner, aX + 20, aY ) );
        add( wxString::Format( wxS( "|RECORD=34|OWNERINDEX=%d|OWNERPARTID=-1|NAME=Designator|TEXT=%s"
                                    "|LOCATION.X=%d|LOCATION.Y=%d|FONTID=1" ),
                               owner, aReference, aX + 40, aY + 10 ) );
    }

    /// A hidden power input of the part added last, named aName
    void HiddenPowerPin( const wxString& aName )
    {
        add( wxString::Format( wxS( "|RECORD=2|OWNERINDEX=%d|OWNERPARTID=1|NAME=%s|DESIGNATOR=2|ELECTRICAL=7"
                                    "|PINCONGLOMERATE=62|PINLENGTH=20|LOCATION.X=0|LOCATION.Y=0" ),
                               m_lastPart, aName ) );
    }

    /// A harness connector of the type aType, its top left at aX, aY, with one entry
    void Harness( const wxString& aType, const wxString& aEntry, int aX, int aY )
    {
        add( wxString::Format( wxS( "|RECORD=215|LOCATION.X=%d|LOCATION.Y=%d|XSIZE=50|YSIZE=100|SIDE=1" ), aX, aY ) );
        add( wxString::Format( wxS( "|RECORD=216|NAME=%s|SIDE=0|DISTANCEFROMTOP=2" ), aEntry ) );
        add( wxString::Format( wxS( "|RECORD=217|TEXT=%s|LOCATION.X=%d|LOCATION.Y=%d" ), aType, aX, aY + 10 ) );
    }

    void Wire( int aX1, int aY1, int aX2, int aY2 ) { line( 27, aX1, aY1, aX2, aY2 ); }
    void Bus( int aX1, int aY1, int aX2, int aY2 ) { line( 26, aX1, aY1, aX2, aY2 ); }

    void Label( const wxString& aName, int aX, int aY )
    {
        add( wxString::Format( wxS( "|RECORD=25|LOCATION.X=%d|LOCATION.Y=%d|TEXT=%s|FONTID=1" ), aX, aY, aName ) );
    }

    void Port( const wxString& aName, int aX, int aY )
    {
        add( wxString::Format( wxS( "|RECORD=18|LOCATION.X=%d|LOCATION.Y=%d|WIDTH=50|HEIGHT=10|STYLE=3|NAME=%s" ), aX,
                               aY, aName ) );
    }

    void Power( const wxString& aName, int aX, int aY )
    {
        add( wxString::Format( wxS( "|RECORD=17|STYLE=2|ORIENTATION=1|LOCATION.X=%d|LOCATION.Y=%d|TEXT=%s" ), aX, aY,
                               aName ) );
    }

    /// A sheet symbol of aFile, its top left at aX, aY, with an entry 50 below it on the left side if named
    void Sheet( const wxString& aFile, int aX, int aY, const wxString& aEntry = wxEmptyString )
    {
        const int owner =
                add( wxString::Format( wxS( "|RECORD=15|LOCATION.X=%d|LOCATION.Y=%d|XSIZE=100|YSIZE=100" ), aX, aY ) );

        add( wxString::Format( wxS( "|RECORD=33|OWNERINDEX=%d|TEXT=%s|LOCATION.X=%d|LOCATION.Y=%d" ), owner, aFile, aX,
                               aY - 110 ) );

        if( !aEntry.IsEmpty() )
        {
            add( wxString::Format( wxS( "|RECORD=16|OWNERINDEX=%d|SIDE=0|DISTANCEFROMTOP=5|NAME=%s" ), owner,
                                   aEntry ) );
        }
    }

    void Write( const wxString& aPath ) const
    {
        wxString text = wxS( "|HEADER=Protel for Windows - Schematic Capture Ascii File Version 5.0|WEIGHT=1\n" );

        for( const wxString& record : m_records )
            text << record << wxS( "\n" );

        wxFFile file( aPath, wxS( "wb" ) );
        BOOST_REQUIRE( file.Write( text ) );
    }

private:
    int add( const wxString& aRecord )
    {
        m_records.push_back( aRecord );
        return static_cast<int>( m_records.size() ) - 1;
    }

    void line( int aRecord, int aX1, int aY1, int aX2, int aY2 )
    {
        add( wxString::Format( wxS( "|RECORD=%d|LOCATIONCOUNT=2|X1=%d|Y1=%d|X2=%d|Y2=%d|LINEWIDTH=1" ), aRecord, aX1,
                               aY1, aX2, aY2 ) );
    }

    std::vector<wxString> m_records;
    int                   m_lastPart = 0;
};


// The net of each part's pin
static std::map<wxString, wxString> partPinNets( SCHEMATIC& aSchematic )
{
    SCH_SHEET_LIST sheets = aSchematic.BuildSheetListSortedByPageNumbers();
    aSchematic.ConnectionGraph()->Recalculate( sheets, true );

    std::map<wxString, wxString> nets;

    for( const SCH_SHEET_PATH& path : sheets )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() )
                continue;

            for( SCH_PIN* pin : symbol->GetPins( &path ) )
            {
                if( SCH_CONNECTION* connection = pin->Connection( &path ) )
                    nets[symbol->GetRef( &path )] = connection->Name();
            }
        }
    }

    return nets;
}


// Import a project of the given sheets, all listed as its documents, and give the net of each part's pin
static std::map<wxString, wxString>
importedPinNets( SETTINGS_MANAGER& aSettings, int aHierarchyMode, const std::map<wxString, ALTIUM_TEXT_SHEET>& aSheets,
                 REPORTER*                                                 aReporter = nullptr,
                 const std::function<void( SCHEMATIC&, const wxString& )>& aSaved = nullptr,
                 bool                                                      aIsPowerPortFirst = false )
{
    KI_TEST::SCOPED_TEMP_DIR    directory( "altium-scope-project" );
    const wxString              root = directory.PathStr() + wxS( "/" );
    std::map<std::string, UTF8> properties;
    int                         index = 0;

    wxFFile project( root + wxS( "scope.PrjPcb" ), wxS( "w" ) );
    BOOST_REQUIRE(
            project.Write( wxString::Format( wxS( "[Design]\nHierarchyMode=%d\nPowerPortNamesTakePriority=%d\n" ),
                                             aHierarchyMode, aIsPowerPortFirst ? 1 : 0 ) ) );
    project.Close();
    properties.emplace( "project_file", UTF8( root + wxS( "scope.PrjPcb" ) ) );

    for( const auto& [name, sheet] : aSheets )
    {
        sheet.Write( root + name );
        properties.emplace( "sch" + std::to_string( index++ ), UTF8( root + name ) );
    }

    SCHEMATIC schematic( &aSettings.Prj() );
    schematic.Reset();

    SCH_IO_ALTIUM plugin;

    if( aReporter )
        plugin.SetReporter( aReporter );

    BOOST_REQUIRE( plugin.LoadSchematicFile( wxEmptyString, &schematic, nullptr, &properties ) );
    schematic.RefreshHierarchy();

    std::map<wxString, wxString> nets = partPinNets( schematic );

    if( aSaved )
        aSaved( schematic, directory.PathStr() + wxS( "/saved/" ) );

    schematic.Reset();
    return nets;
}


// With the Global and Flat scopes ports join by name across sheets, also across the sheets below sheet symbols, and
// Automatic is Flat where there are ports but no sheet entry (#1220)
BOOST_AUTO_TEST_CASE( AltiumPortsJoinAcrossSubsheetsWhereTheScopeSaysSo )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    sheets[wxS( "top.SchDoc" )].Sheet( wxS( "a.SchDoc" ), 200, 600 );
    sheets[wxS( "top.SchDoc" )].Sheet( wxS( "b.SchDoc" ), 500, 600 );

    for( const auto& [file, reference] :
         { std::make_pair( wxS( "a.SchDoc" ), wxS( "R1" ) ), std::make_pair( wxS( "b.SchDoc" ), wxS( "R2" ) ) } )
    {
        sheets[file].Part( reference, 200, 400 );
        sheets[file].Wire( 100, 400, 200, 400 );
        sheets[file].Port( wxS( "SIG" ), 50, 400 );
    }

    for( int mode : { 0, 1, 3 } )
    {
        std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, mode, sheets );
        BOOST_TEST_CONTEXT( "HierarchyMode " << mode )
        {
            BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );
        }
    }

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets );
    BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
}


// Strict Hierarchical keeps power objects on their own sheet (#1220)
BOOST_AUTO_TEST_CASE( AltiumStrictHierarchicalKeepsPowerLocal )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;

    for( const auto& [file, reference] :
         { std::make_pair( wxS( "a.SchDoc" ), wxS( "R1" ) ), std::make_pair( wxS( "b.SchDoc" ), wxS( "R2" ) ) } )
    {
        sheets[file].Part( reference, 200, 400 );
        sheets[file].Wire( 100, 400, 200, 400 );
        sheets[file].Power( wxS( "VCC" ), 100, 400 );
    }

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );

    nets = importedPinNets( m_settingsManager, 4, sheets );
    BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
}


// With the Hierarchical scope a port on a power object's net makes that object local to its sheet, so that it leaves
// only by the sheet entry (#1220)
BOOST_AUTO_TEST_CASE( AltiumPortMakesAPowerObjectLocal )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];

    top.Sheet( wxS( "child.SchDoc" ), 400, 600, wxS( "OUT" ) );
    top.Part( wxS( "R3" ), 300, 550 );
    top.Wire( 300, 550, 400, 550 );
    top.Part( wxS( "R2" ), 200, 300 );
    top.Wire( 100, 300, 200, 300 );
    top.Power( wxS( "VCC" ), 100, 300 );

    ALTIUM_TEXT_SHEET& child = sheets[wxS( "child.SchDoc" )];
    child.Part( wxS( "R1" ), 200, 400 );
    child.Wire( 100, 400, 200, 400 );
    child.Power( wxS( "VCC" ), 150, 400 );
    child.Port( wxS( "OUT" ), 50, 400 );

    for( int mode : { 0, 2, 4 } )
    {
        std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, mode, sheets );

        BOOST_TEST_CONTEXT( "HierarchyMode " << mode )
        {
            BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R3" )] );
            BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
        }
    }
}


// A port makes local only the power object on whose own wire it is.  Another wire with the port, joined to the
// object's by a net label alone, leaves the object global (#1220)
BOOST_AUTO_TEST_CASE( AltiumPortBehindANetLabelLeavesPowerGlobal )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    first = sheets[wxS( "a.SchDoc" )];

    first.Part( wxS( "R1" ), 200, 400 );
    first.Wire( 100, 400, 200, 400 );
    first.Power( wxS( "VCC" ), 100, 400 );
    first.Label( wxS( "LINK" ), 150, 400 );

    first.Part( wxS( "R3" ), 200, 300 );
    first.Wire( 100, 300, 200, 300 );
    first.Label( wxS( "LINK" ), 150, 300 );
    first.Port( wxS( "OUT" ), 50, 300 );

    ALTIUM_TEXT_SHEET& second = sheets[wxS( "b.SchDoc" )];
    second.Part( wxS( "R2" ), 200, 400 );
    second.Wire( 100, 400, 200, 400 );
    second.Power( wxS( "VCC" ), 100, 400 );

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R3" )] );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );
}


// A port at one of two power objects of a name makes that name local to the sheet: the sheet's pins stay together,
// apart from the other sheets' (#1220)
BOOST_AUTO_TEST_CASE( AltiumPortAtOnePowerObjectMakesItsNameLocal )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    first = sheets[wxS( "a.SchDoc" )];

    first.Part( wxS( "R1" ), 200, 400 );
    first.Wire( 100, 400, 200, 400 );
    first.Power( wxS( "VCC" ), 100, 400 );

    // the port ends at the object's own connection point
    first.Part( wxS( "R3" ), 200, 300 );
    first.Wire( 100, 300, 200, 300 );
    first.Power( wxS( "VCC" ), 100, 300 );
    first.Port( wxS( "VCC" ), 50, 300 );

    ALTIUM_TEXT_SHEET& second = sheets[wxS( "b.SchDoc" )];
    second.Part( wxS( "R2" ), 200, 400 );
    second.Wire( 100, 400, 200, 400 );
    second.Power( wxS( "VCC" ), 100, 400 );

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R3" )] );
    BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
}


// A local power object stays local, and a global one of another name global, once the schematic is saved (#1220)
BOOST_AUTO_TEST_CASE( AltiumLocalPowerSurvivesSaving )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];

    top.Sheet( wxS( "child.SchDoc" ), 400, 600, wxS( "OUT" ) );
    top.Part( wxS( "R3" ), 300, 550 );
    top.Wire( 300, 550, 400, 550 );
    top.Part( wxS( "R2" ), 200, 300 );
    top.Wire( 100, 300, 200, 300 );
    top.Power( wxS( "VCC" ), 100, 300 );
    top.Part( wxS( "R4" ), 200, 200 );
    top.Wire( 100, 200, 200, 200 );
    top.Power( wxS( "GND" ), 100, 200 );

    ALTIUM_TEXT_SHEET& child = sheets[wxS( "child.SchDoc" )];
    child.Part( wxS( "R1" ), 200, 400 );
    child.Wire( 100, 400, 200, 400 );
    child.Power( wxS( "VCC" ), 150, 400 );
    child.Port( wxS( "OUT" ), 50, 400 );
    child.Part( wxS( "R5" ), 200, 300 );
    child.Wire( 100, 300, 200, 300 );
    child.Power( wxS( "GND" ), 100, 300 );

    std::map<wxString, wxString> reloaded;
    std::map<wxString, bool>     isLocal;

    auto saveAndLoad = [&]( SCHEMATIC& aSchematic, const wxString& aDirectory )
    {
        BOOST_REQUIRE( wxFileName::Mkdir( aDirectory ) );

        SCH_IO_KICAD_SEXPR io;
        SCH_SHEET*         topSheet = aSchematic.GetTopLevelSheets()[0];
        SCH_SCREENS        screens( aSchematic.Root() );

        for( size_t i = 0; i < screens.GetCount(); ++i )
        {
            SCH_SHEET* sheet = screens.GetSheet( i );

            if( !sheet->IsVirtualRootSheet() )
                io.SaveSchematicFile( aDirectory + sheet->GetFileName(), sheet, &aSchematic );
        }

        SCHEMATIC loaded( &m_settingsManager.Prj() );
        loaded.Reset();

        SCH_SHEET* empty = loaded.GetTopLevelSheet( 0 );
        SCH_SHEET* root = io.LoadSchematicFile( aDirectory + topSheet->GetFileName(), &loaded );
        BOOST_REQUIRE( root );
        loaded.AddTopLevelSheet( root );
        loaded.RemoveTopLevelSheet( empty );
        delete empty;

        SCH_SCREENS loadedScreens( loaded.Root() );

        for( SCH_SCREEN* screen = loadedScreens.GetFirst(); screen; screen = loadedScreens.GetNext() )
        {
            screen->UpdateLocalLibSymbolLinks();

            for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
            {
                SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                if( symbol->IsPower() && symbol->IsLocalPower() )
                {
                    isLocal[symbol->GetField( FIELD_T::VALUE )->GetText()] = true;
                    BOOST_CHECK( symbol->GetLibSymbolRef()->GetDescription().Contains( wxS( "local label" ) ) );
                }
            }
        }

        loaded.RefreshHierarchy();
        reloaded = partPinNets( loaded );
        loaded.Reset();
    };

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets, nullptr, saveAndLoad );

    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R3" )] );
    BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
    BOOST_CHECK_EQUAL( nets[wxS( "R4" )], nets[wxS( "R5" )] );
    BOOST_CHECK( reloaded == nets );
    BOOST_CHECK( isLocal.count( wxS( "VCC" ) ) );
    BOOST_CHECK( !isLocal.count( wxS( "GND" ) ) );
}


// With the Hierarchical scopes a port joins only the sheet entry above it, so the ports of two sheets which no sheet
// symbol places do not join (#1220)
BOOST_AUTO_TEST_CASE( AltiumPortsOfTopSheetsStayApartWhereHierarchical )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;

    for( const auto& [file, reference] :
         { std::make_pair( wxS( "a.SchDoc" ), wxS( "R1" ) ), std::make_pair( wxS( "b.SchDoc" ), wxS( "R2" ) ) } )
    {
        sheets[file].Part( reference, 200, 400 );
        sheets[file].Wire( 100, 400, 200, 400 );
        sheets[file].Port( wxS( "SIG" ), 50, 400 );
    }

    // no sheet entry: Automatic is Flat
    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 0, sheets );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );

    for( int mode : { 2, 4 } )
    {
        nets = importedPinNets( m_settingsManager, mode, sheets );
        BOOST_TEST_CONTEXT( "HierarchyMode " << mode )
        {
            BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
        }
    }
}


// A port and a net label of one name with no wire between them are two nets to Altium in the hierarchical scopes, and
// one net to KiCad, so the port takes a name of its own.  Where a label of the name is on the port's own wire, the other
// labels of the name join it there, and nothing is renamed (#1369)
BOOST_AUTO_TEST_CASE( AltiumPortAndUnwiredLabelOfItsNameStayApart )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];

    top.Sheet( wxS( "kid.SchDoc" ), 400, 600, wxS( "Sig" ) );
    top.Part( wxS( "R1" ), 300, 550 );
    top.Wire( 300, 550, 400, 550 );

    // the port's own wire, and two wires with a label of its name
    ALTIUM_TEXT_SHEET& kid = sheets[wxS( "kid.SchDoc" )];
    kid.Part( wxS( "R2" ), 200, 500 );
    kid.Wire( 100, 500, 200, 500 );
    kid.Port( wxS( "Sig" ), 50, 500 );
    kid.Part( wxS( "R3" ), 200, 400 );
    kid.Wire( 100, 400, 200, 400 );
    kid.Label( wxS( "SIG" ), 150, 400 );
    kid.Part( wxS( "R4" ), 200, 300 );
    kid.Wire( 100, 300, 200, 300 );
    kid.Label( wxS( "SIG" ), 150, 300 );

    for( int mode : { 0, 2, 4 } )
    {
        WX_STRING_REPORTER           reporter;
        std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, mode, sheets, &reporter );

        BOOST_TEST_CONTEXT( "HierarchyMode " << mode )
        {
            BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );
            BOOST_CHECK_EQUAL( nets[wxS( "R3" )], nets[wxS( "R4" )] );
            BOOST_CHECK_NE( nets[wxS( "R2" )], nets[wxS( "R3" )] );

            // the board's net of the labels keeps its name, and the change is told
            BOOST_CHECK_EQUAL( nets[wxS( "R3" )].AfterLast( '/' ).Upper(), wxString( "SIG" ) );
            BOOST_CHECK( reporter.GetMessages().Contains( wxS( "SIG_port" ) )
                         || reporter.GetMessages().Contains( wxS( "Sig_port" ) ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( AltiumPortWithALabelOfItsNameOnItsWireIsNotRenamed )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];

    top.Sheet( wxS( "kid.SchDoc" ), 400, 600, wxS( "SIG" ) );
    top.Part( wxS( "R1" ), 300, 550 );
    top.Wire( 300, 550, 400, 550 );

    ALTIUM_TEXT_SHEET& kid = sheets[wxS( "kid.SchDoc" )];
    kid.Part( wxS( "R2" ), 200, 500 );
    kid.Wire( 100, 500, 200, 500 );
    kid.Port( wxS( "SIG" ), 50, 500 );
    kid.Label( wxS( "SIG" ), 150, 500 );
    kid.Part( wxS( "R3" ), 200, 400 );
    kid.Wire( 100, 400, 200, 400 );
    kid.Label( wxS( "SIG" ), 150, 400 );

    // the same through a label of another name, which two wires share
    kid.Part( wxS( "R4" ), 200, 300 );
    kid.Wire( 100, 300, 200, 300 );
    kid.Port( wxS( "VIA" ), 50, 300 );
    kid.Label( wxS( "MID" ), 150, 300 );
    kid.Part( wxS( "R5" ), 200, 200 );
    kid.Wire( 100, 200, 200, 200 );
    kid.Label( wxS( "MID" ), 120, 200 );
    kid.Label( wxS( "VIA" ), 180, 200 );
    kid.Part( wxS( "R6" ), 200, 100 );
    kid.Wire( 100, 100, 200, 100 );
    kid.Label( wxS( "VIA" ), 150, 100 );

    WX_STRING_REPORTER           reporter;
    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets, &reporter );

    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );
    BOOST_CHECK_EQUAL( nets[wxS( "R2" )], nets[wxS( "R3" )] );
    BOOST_CHECK_EQUAL( nets[wxS( "R4" )], nets[wxS( "R6" )] );
    BOOST_CHECK( !reporter.GetMessages().Contains( wxS( "_port" ) ) );
}


// The files of one sheet symbol are read at the same coordinates before each is moved below the last, so what one
// holds must not settle a port's side or a label's form on another (#1220)
BOOST_AUTO_TEST_CASE( AltiumFilesOfOneSheetSymbolDoNotShapeEachOther )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];

    top.Sheet( wxS( "one.SchDoc;two.SchDoc" ), 400, 600, wxS( "P" ) );
    top.Part( wxS( "R3" ), 300, 550 );
    top.Wire( 300, 550, 400, 550 );

    // buses of the first page where the second has its port's other end and its net labels
    sheets[wxS( "one.SchDoc" )].Bus( 100, 500, 200, 500 );
    sheets[wxS( "one.SchDoc" )].Bus( 100, 300, 200, 300 );

    ALTIUM_TEXT_SHEET& two = sheets[wxS( "two.SchDoc" )];
    two.Part( wxS( "R1" ), 300, 500 );
    two.Wire( 250, 500, 300, 500 );
    two.Port( wxS( "P" ), 200, 500 );

    two.Part( wxS( "R4" ), 200, 300 );
    two.Wire( 100, 300, 200, 300 );
    two.Label( wxS( "N" ), 150, 300 );
    two.Part( wxS( "R5" ), 200, 200 );
    two.Wire( 100, 200, 200, 200 );
    two.Label( wxS( "N" ), 150, 200 );

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R3" )] );
    BOOST_CHECK_EQUAL( nets[wxS( "R4" )], nets[wxS( "R5" )] );
}


// The design's own drawing of a part stays, whatever the project's source library has under its name (#1220)
BOOST_AUTO_TEST_CASE( AltiumSourceLibraryDoesNotReplaceAPlacedPart )
{
    KI_TEST::SCOPED_TEMP_DIR projectDir( "altium-newer-library" );

    {
        wxFFile table( projectDir.ChildPathStr( wxS( "sym-lib-table" ) ), wxS( "wb" ) );
        BOOST_REQUIRE( table.Write( wxS( "(sym_lib_table\n  (version 7)\n"
                                         "  (lib (name \"mounting_holes\") (type \"KiCad\")"
                                         " (uri \"" )
                                    + projectDir.ChildPathStr( wxS( "newer.kicad_sym" ) )
                                    + wxS( "\") (options \"\") (descr \"\"))\n)\n" ) ) );

        // the part of the same name, since given a description the design has never seen
        wxFFile library( projectDir.ChildPathStr( wxS( "newer.kicad_sym" ) ), wxS( "wb" ) );
        BOOST_REQUIRE( library.Write( wxS( "(kicad_symbol_lib (version 20231120) (generator \"kicad_symbol_editor\")\n"
                                           "  (symbol \"MH M3\"\n"
                                           "    (property \"Reference\" \"H\" (at 0 0 0))\n"
                                           "    (property \"Value\" \"MH M3\" (at 0 0 0))\n"
                                           "    (property \"Description\" \"newer than the design\" (at 0 0 0))\n"
                                           "  )\n)\n" ) ) );
    }

    LIBRARY_MANAGER& manager = Pgm().GetLibraryManager();
    manager.LoadProjectTables( projectDir.PathStr() );

    std::map<std::string, UTF8> properties;
    properties[IMPORT_PROJ_PROPS::SOURCE_SYM_LIBS] = "mounting_holes";

    SCH_IO_ALTIUM plugin;
    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( dataFile( "1_cover.SchDoc" ), &m_schematic, nullptr, &properties );
    BOOST_REQUIRE( rootSheet );

    int holes = 0;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_SYMBOL_T ) )
    {
        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

        if( symbol->GetLibId().GetUniStringLibItemName() != wxS( "MH M3" ) )
            continue;

        holes++;
        BOOST_REQUIRE( symbol->GetLibSymbolRef() );
        BOOST_CHECK( !symbol->GetPins( nullptr ).empty() );
        BOOST_CHECK_NE( symbol->GetLibSymbolRef()->GetDescription(), wxString( wxS( "newer than the design" ) ) );
    }

    BOOST_CHECK_GT( holes, 0 );
    manager.LoadProjectTables( m_settingsManager.Prj().GetProjectDirectory() );
}


// A sheet used twice is one sheet to Altium in the Flat and Global scopes; the report says how it came in (#1220)
BOOST_AUTO_TEST_CASE( AltiumRepeatedSheetInAFlatScopeIsReportedOnce )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    sheets[wxS( "top.SchDoc" )].Sheet( wxS( "twice.SchDoc" ), 200, 600 );
    sheets[wxS( "top.SchDoc" )].Sheet( wxS( "twice.SchDoc" ), 500, 600 );
    sheets[wxS( "twice.SchDoc" )].Part( wxS( "R1" ), 200, 400 );
    sheets[wxS( "twice.SchDoc" )].Wire( 100, 400, 200, 400 );
    sheets[wxS( "twice.SchDoc" )].Port( wxS( "SIG" ), 50, 400 );

    for( const auto& [mode, reports] : { std::make_pair( 1, 1 ), std::make_pair( 3, 1 ), std::make_pair( 2, 0 ) } )
    {
        WX_STRING_REPORTER reporter;
        importedPinNets( m_settingsManager, mode, sheets, &reporter );

        wxString text = reporter.GetMessages();
        BOOST_TEST_CONTEXT( "HierarchyMode " << mode )
        {
            BOOST_CHECK_EQUAL( text.Replace( wxS( "'twice' is used more than once" ), wxEmptyString ), reports );
        }
    }
}


// Strict Hierarchical cannot keep a part's hidden power pin to its sheet, and the report says so (#1220)
BOOST_AUTO_TEST_CASE( AltiumStrictHierarchicalReportsHiddenPowerPins )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;

    for( const auto& [file, reference] :
         { std::make_pair( wxS( "a.SchDoc" ), wxS( "R1" ) ), std::make_pair( wxS( "b.SchDoc" ), wxS( "R2" ) ) } )
    {
        sheets[file].Part( reference, 200, 400 );
        sheets[file].HiddenPowerPin( wxS( "VDD" ) );
    }

    for( const auto& [mode, reports] : { std::make_pair( 4, 1 ), std::make_pair( 2, 0 ) } )
    {
        WX_STRING_REPORTER reporter;
        importedPinNets( m_settingsManager, mode, sheets, &reporter );

        wxString text = reporter.GetMessages();
        BOOST_TEST_CONTEXT( "HierarchyMode " << mode )
        {
            BOOST_CHECK_EQUAL( text.Replace( wxS( "hidden power pins" ), wxEmptyString ), reports );
        }
    }
}


// https://gitlab.com/kicad/code/kicad/-/issues/26128
// Altium's standard sheet styles are its own sizes: its "A3" is 1550 x 1110 in 10 mil units,
// not ISO A3, and the drawing fills it. The title block carries the document's own date, here
// its DocumentDate parameter, and the template's =CurrentDate shows that date rather than the
// day the import is opened.
BOOST_AUTO_TEST_CASE( Issue26128_AltiumSheetSizeAndDate )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue26128DataFile( wxT( "sheet_template.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    const PAGE_INFO& page = screen->GetPageSettings();
    BOOST_CHECK( page.GetType() == PAGE_SIZE_TYPE::User );
    BOOST_CHECK_EQUAL( page.GetWidthMils(), 15500 );
    BOOST_CHECK_EQUAL( page.GetHeightMils(), 11100 );

    // Altium's y is flipped about the sheet's own height
    std::vector<SCH_LINE*> wires;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
        wires.push_back( static_cast<SCH_LINE*>( item ) );

    BOOST_REQUIRE_EQUAL( wires.size(), 1 );
    BOOST_CHECK_EQUAL( wires.front()->GetStartPoint().y, schIUScale.MilsToIU( 11100 - 10000 ) );

    BOOST_CHECK_EQUAL( screen->GetTitleBlock().GetDate(), wxT( "4/22/2024" ) );

    std::vector<SCH_TEXT*> texts;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXT_T ) )
        texts.push_back( static_cast<SCH_TEXT*>( item ) );

    BOOST_REQUIRE_EQUAL( texts.size(), 1 );
    BOOST_CHECK_EQUAL( texts.front()->GetText(), wxT( "${ISSUE_DATE}" ) );
}


// A net label whose text is only a backslash, an overline marker with no text, draws nothing and
// names nothing. It must not become a label with an empty name, which ERC reports.
BOOST_AUTO_TEST_CASE( AltiumNetLabelOfOnlyBackslashesIsDropped )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( netLabelBackslashDataFile( wxT( "net_label_backslash.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    std::vector<wxString> texts;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
        texts.push_back( static_cast<SCH_LABEL*>( item )->GetText() );

    BOOST_CHECK_EQUAL( texts.size(), 1 );
    BOOST_CHECK( texts.size() == 1 && texts[0] == wxT( "VCC" ) );
}


// Altium gives each wire one of four line widths (Smallest, Small, Medium, Large: 1, 10, 30 and
// 50 mil) and a colour, dark blue by default. The importer must keep both.
BOOST_AUTO_TEST_CASE( AltiumWireWidthsAndColours )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( wireStyleDataFile( wxT( "wire_style.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    // Altium y, in 10 mil units, to width in mil and colour
    const std::map<int, std::pair<int, COLOR4D>> expected = {
        { 100, { 1, COLOR4D( 1.0, 0.0, 0.0, 1.0 ) } },
        { 200, { 10, COLOR4D( 0.0, 0.0, 128.0 / 255.0, 1.0 ) } },
        { 300, { 30, COLOR4D( 0.0, 128.0 / 255.0, 0.0, 1.0 ) } },
        { 400, { 50, COLOR4D( 0.0, 0.0, 1.0, 1.0 ) } },
    };

    const int gridPitch = m_schematic.Settings().m_ConnectionGridSize;
    const int pageHeight = screen->GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
    const int flipY = ( pageHeight / gridPitch ) * gridPitch;

    int checked = 0;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
    {
        SCH_LINE* wire = static_cast<SCH_LINE*>( item );
        int       altiumY = schIUScale.IUToMils( flipY - wire->GetStartPoint().y ) / 10;

        BOOST_TEST_CONTEXT( "wire at Altium y " << altiumY )
        {
            BOOST_REQUIRE( expected.count( altiumY ) );

            const auto& [widthMils, colour] = expected.at( altiumY );
            BOOST_CHECK_EQUAL( wire->GetStroke().GetWidth(), schIUScale.MilsToIU( widthMils ) );
            BOOST_CHECK_EQUAL( wire->GetStroke().GetColor(), colour );
        }

        checked++;
    }

    BOOST_CHECK_EQUAL( checked, 4 );
}


// A polygon or a signal harness without a vertex is left out
BOOST_AUTO_TEST_CASE( AltiumShapesWithoutVerticesAreSkipped )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( issue1214DataFile( wxT( "empty_shapes.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    int wires = 0;
    int others = 0;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items() )
    {
        if( item->Type() == SCH_LINE_T && static_cast<SCH_LINE*>( item )->IsWire() )
            wires++;
        else
            others++;
    }

    BOOST_CHECK_EQUAL( wires, 1 );
    BOOST_CHECK_EQUAL( others, 0 );
}


// An Altium text frame keeps its box with the text flowing from the top, its text margin on every
// side, its border's width (one of Altium's four) and colour when it shows one, and its fill,
// white by default, when it is solid.
BOOST_AUTO_TEST_CASE( AltiumTextFrames )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet = plugin.LoadSchematicFile( textFramesDataFile( wxT( "text_frames.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    std::map<wxString, SCH_TEXTBOX*> boxes;

    for( SCH_ITEM* item : rootSheet->GetScreen()->Items().OfType( SCH_TEXTBOX_T ) )
        boxes[static_cast<SCH_TEXTBOX*>( item )->GetText()] = static_cast<SCH_TEXTBOX*>( item );

    BOOST_REQUIRE_EQUAL( boxes.size(), 2 );

    SCH_TEXTBOX* boxed = boxes.at( wxT( "Boxed note" ) );
    BOOST_CHECK( boxed->GetStart().x < boxed->GetEnd().x );
    BOOST_CHECK( boxed->GetStart().y < boxed->GetEnd().y );
    BOOST_CHECK_EQUAL( boxed->GetVertJustify(), GR_TEXT_V_ALIGN_TOP );
    BOOST_CHECK_EQUAL( boxed->GetMarginLeft(), schIUScale.MilsToIU( 5 ) );
    BOOST_CHECK_EQUAL( boxed->GetMarginTop(), schIUScale.MilsToIU( 5 ) );
    BOOST_CHECK_EQUAL( boxed->GetStroke().GetWidth(), schIUScale.MilsToIU( 30 ) );
    BOOST_CHECK_EQUAL( boxed->GetStroke().GetColor(), COLOR4D( 128 / 255.0, 0.0, 0.0, 1.0 ) );
    BOOST_CHECK( boxed->GetFillMode() == FILL_T::FILLED_WITH_COLOR );
    BOOST_CHECK_EQUAL( boxed->GetFillColor(), COLOR4D( 1.0, 1.0, 1.0, 1.0 ) );

    SCH_TEXTBOX* plain = boxes.at( wxT( "Plain note" ) );
    BOOST_CHECK( plain->GetStroke().GetWidth() < 0 );
    BOOST_CHECK( !plain->IsSolidFill() );
}


// https://gitlab.com/kicad/code/kicad/-/issues/26128
// Altium draws a sheet's border and zone references itself and its template's lines and texts
// on every sheet; none of it is part of the drawing. They become the schematic's drawing sheet,
// embedded in it and set for the project, rather than items pasted onto the sheet. Altium's
// special strings become the title block's variables, and the title block is filled from the
// sheet's parameters.
BOOST_AUTO_TEST_CASE( Issue26128_TemplateAsDrawingSheet )
{
    SCH_IO_ALTIUM plugin;

    SCH_SHEET* rootSheet =
            plugin.LoadSchematicFile( issue26128DataFile( wxT( "drawing_sheet.SchDoc" ) ), &m_schematic );
    BOOST_REQUIRE( rootSheet );

    SCH_SCREEN* screen = rootSheet->GetScreen();
    BOOST_REQUIRE( screen );

    // Only the sheet's own text is on the sheet
    std::vector<SCH_TEXT*> texts;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXT_T ) )
        texts.push_back( static_cast<SCH_TEXT*>( item ) );

    BOOST_REQUIRE_EQUAL( texts.size(), 1 );
    BOOST_CHECK_EQUAL( texts.front()->GetText(), wxT( "Free text" ) );
    BOOST_CHECK( screen->Items().OfType( SCH_LINE_T ).empty() );
    BOOST_CHECK( screen->Items().OfType( SCH_SHAPE_T ).empty() );

    // The title block takes the sheet's parameters, in the fields the special strings name
    const TITLE_BLOCK& titleBlock = screen->GetTitleBlock();
    BOOST_CHECK_EQUAL( titleBlock.GetTitle(), wxT( "Test board" ) );
    BOOST_CHECK_EQUAL( titleBlock.GetComment( 0 ), wxT( "CD001" ) );
    BOOST_CHECK_EQUAL( titleBlock.GetComment( 5 ), wxT( "J. Smith" ) );

    // The drawing sheet is embedded under the template's name and set for the project
    const wxString drawingSheetName = m_schematic.Settings().m_SchDrawingSheetFileName;
    BOOST_CHECK_EQUAL( drawingSheetName, wxT( "kicad-embed://House_A4.kicad_wks" ) );

    const EMBEDDED_FILES::EMBEDDED_FILE* file =
            m_schematic.GetEmbeddedFiles()->GetEmbeddedFile( wxT( "House_A4.kicad_wks" ) );
    BOOST_REQUIRE( file );
    BOOST_CHECK( file->type == EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::WORKSHEET );

    std::string   content( file->decompressedData.begin(), file->decompressedData.end() );
    DS_DATA_MODEL model;
    model.SetPageLayout( content.c_str() );

    BOOST_CHECK_EQUAL( model.GetLeftMargin(), 0.0 );
    BOOST_CHECK_EQUAL( model.GetTopMargin(), 0.0 );

    // In page mm from the top left corner; the sheet is 1000 x 800 Altium units, 254 x 203.2 mm
    std::multiset<std::tuple<int, int, int, int, int, int>> shapes;
    std::map<wxString, std::vector<DS_DATA_ITEM_TEXT*>>     textsByName;

    auto um = []( double aMM )
    {
        return KiROUND( aMM * 1000.0 );
    };

    for( DS_DATA_ITEM* item : model.GetItems() )
    {
        BOOST_CHECK( item->m_Pos.m_Anchor == LT_CORNER );

        if( item->GetType() == DS_DATA_ITEM::DS_TEXT )
        {
            DS_DATA_ITEM_TEXT* text = static_cast<DS_DATA_ITEM_TEXT*>( item );
            textsByName[text->m_TextBase].push_back( text );
            continue;
        }

        shapes.emplace( item->GetType(), um( item->m_Pos.m_Pos.x ), um( item->m_Pos.m_Pos.y ),
                        um( item->m_End.m_Pos.x ), um( item->m_End.m_Pos.y ), um( item->m_LineWidth ) );
    }

    const std::multiset<std::tuple<int, int, int, int, int, int>> expectedShapes = {
        // Altium's border: the page edge and the zone margin, 20 units in
        { DS_DATA_ITEM::DS_RECT, 0, 203200, 254000, 0, 42 },
        { DS_DATA_ITEM::DS_RECT, 5080, 198120, 248920, 5080, 42 },
        // four zone columns and two rows, divided on both sides
        { DS_DATA_ITEM::DS_SEGMENT, 63500, 0, 63500, 5080, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 63500, 203200, 63500, 198120, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 127000, 0, 127000, 5080, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 127000, 203200, 127000, 198120, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 190500, 0, 190500, 5080, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 190500, 203200, 190500, 198120, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 0, 101600, 5080, 101600, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 254000, 101600, 248920, 101600, 25 },
        // the template's line, polyline and rectangle in Altium's line widths
        { DS_DATA_ITEM::DS_SEGMENT, 147320, 182880, 248920, 182880, 254 },
        { DS_DATA_ITEM::DS_SEGMENT, 147320, 198120, 147320, 177800, 25 },
        { DS_DATA_ITEM::DS_SEGMENT, 147320, 177800, 248920, 177800, 25 },
        { DS_DATA_ITEM::DS_RECT, 147320, 198120, 248920, 177800, 254 },
    };

    BOOST_CHECK( shapes == expectedShapes );

    // Zone references, each twice, and the template's texts with its special strings as variables
    for( const wxString& zone : { wxT( "1" ), wxT( "2" ), wxT( "3" ), wxT( "4" ), wxT( "A" ), wxT( "B" ) } )
        BOOST_CHECK_EQUAL( textsByName[zone].size(), 2 );

    BOOST_REQUIRE_EQUAL( textsByName[wxT( "${TITLE}" )].size(), 1 );
    BOOST_REQUIRE_EQUAL( textsByName[wxT( "${COMMENT6}" )].size(), 1 );
    BOOST_REQUIRE_EQUAL( textsByName[wxT( "Drawn by:" )].size(), 1 );
    BOOST_CHECK_EQUAL( textsByName.size(), 9 );

    // The first zone column's references are centred on it, in the system font
    for( DS_DATA_ITEM_TEXT* zone : textsByName[wxT( "1" )] )
    {
        BOOST_CHECK_EQUAL( um( zone->m_Pos.m_Pos.x ), 31750 );
        BOOST_CHECK( zone->m_Hjustify == GR_TEXT_H_ALIGN_CENTER );
        BOOST_CHECK( zone->m_Vjustify == GR_TEXT_V_ALIGN_CENTER );
        BOOST_REQUIRE( zone->m_Font );
        BOOST_CHECK_EQUAL( zone->m_Font->GetName(), KIFONT::FONT::GetFont( wxT( "Times New Roman" ) )->GetName() );
    }

    // A template text keeps its font, size and colour, anchored at its bottom left corner
    DS_DATA_ITEM_TEXT* title = textsByName[wxT( "${TITLE}" )].front();
    KIFONT::FONT*      arial = KIFONT::FONT::GetFont( wxT( "Arial" ) );

    BOOST_REQUIRE( title->m_Font );
    BOOST_CHECK_EQUAL( title->m_Font->GetName(), arial->GetName() );
    BOOST_CHECK( title->m_Hjustify == GR_TEXT_H_ALIGN_LEFT );
    BOOST_CHECK( title->m_Vjustify == GR_TEXT_V_ALIGN_BOTTOM );
    BOOST_CHECK_EQUAL( um( title->m_Pos.m_Pos.x ), 177800 );
    BOOST_CHECK_EQUAL( title->m_TextColor, COLOR4D( 0.0, 0.0, 128.0 / 255.0, 1.0 ) );

    if( arial->IsOutline() )
    {
        double size = static_cast<KIFONT::OUTLINE_FONT*>( arial )->GetTextSizeForAscentPlusDescent(
                schIUScale.MilsToIU( 80 ) );
        BOOST_CHECK_CLOSE( title->m_TextSize.y, schIUScale.IUTomm( KiROUND( size ) ), 0.01 );
    }

    // Placed within its 8 point cell of its anchor, 60 units up the sheet
    BOOST_CHECK_LT( std::abs( title->m_Pos.m_Pos.y - ( 203.2 - 60 * 0.254 ) ), 8 * 0.254 );
}


/// Two imports of one project number and name its channels alike: the identifiers an import makes are new each time,
/// so nothing may be ordered by them (#1236)
BOOST_AUTO_TEST_CASE( RepeatedChannelsOfTwoSheetsAreNumberedAlikeOnEveryImport )
{
    wxFileName directory( wxFileName::CreateTempFileName( wxS( "altium_channels" ) ) );
    wxRemoveFile( directory.GetFullPath() );
    BOOST_REQUIRE( wxFileName::Mkdir( directory.GetFullPath() ) );
    const wxString root = directory.GetFullPath() + wxFileName::GetPathSeparator();

    // Two sheets which each repeat the same channel sheet three times
    BOOST_REQUIRE( wxCopyFile( issue24861DataFile( wxS( "Repeated_Schematic.SchDoc" ) ), root + wxS( "One.SchDoc" ) ) );
    BOOST_REQUIRE( wxCopyFile( issue24861DataFile( wxS( "Repeated_Schematic.SchDoc" ) ), root + wxS( "Two.SchDoc" ) ) );
    BOOST_REQUIRE( wxCopyFile( issue24861DataFile( wxS( "Channel.SchDoc" ) ), root + wxS( "Channel.SchDoc" ) ) );
    BOOST_REQUIRE( wxCopyFile( issue24861DataFile( wxS( "Repeated_Schematic.PrjPcb" ) ), root + wxS( "Two.PrjPcb" ) ) );

    auto import = [&]()
    {
        SETTINGS_MANAGER settings;
        settings.LoadProject( "" );

        SCHEMATIC schematic( nullptr );
        schematic.SetProject( &settings.Prj() );
        schematic.Reset();

        std::map<std::string, UTF8> properties;
        properties.emplace( "project_file", UTF8( root + wxS( "Two.PrjPcb" ) ) );
        properties.emplace( "sch0", UTF8( root + wxS( "One.SchDoc" ) ) );
        properties.emplace( "sch1", UTF8( root + wxS( "Two.SchDoc" ) ) );
        properties.emplace( "sch2", UTF8( root + wxS( "Channel.SchDoc" ) ) );

        SCH_IO_ALTIUM plugin;
        BOOST_REQUIRE( plugin.LoadSchematicFile( wxEmptyString, &schematic, nullptr, &properties ) );

        std::map<wxString, wxString> sheets;

        for( const SCH_SHEET_PATH& path : schematic.Hierarchy() )
        {
            sheets[path.PathHumanReadable( false )] =
                    path.GetPageNumber() + wxS( " " ) + schematic.GetRefSuffix( path );
        }

        schematic.Reset();
        return sheets;
    };

    const std::map<wxString, wxString> first = import();
    BOOST_REQUIRE_EQUAL( first.size(), 8 );

    // Left to the identifiers, the two come in either order, so twelve imports agree once in two thousand runs
    for( int i = 0; i < 12; ++i )
    {
        const std::map<wxString, wxString> again = import();
        BOOST_REQUIRE( again == first );
    }

    wxFileName::Rmdir( directory.GetFullPath(), wxPATH_RMDIR_RECURSIVE );
}


// A signal harness which only passes through a sheet has no connector there: its net label takes the type of the
// port and the sheet entry at its ends (#1247)
BOOST_AUTO_TEST_CASE( HarnessPassingThroughASheetKeepsItsType )
{
    KI_TEST::SCOPED_TEMP_DIR directory( "altium-harness-through" );

    const wxString header = wxS( "|HEADER=Protel for Windows - Schematic Capture Ascii File Version 5.0|WEIGHT=1\n"
                                 "|RECORD=31|FONTIDCOUNT=1|SIZE1=10|FONTNAME1=Times New Roman|USECUSTOMSHEET=T"
                                 "|CUSTOMX=1000|CUSTOMY=800|SHEETSTYLE=0|SYSTEMFONT=1\n" );

    auto write = [&]( const wxString& aName, const wxString& aRecords )
    {
        wxFFile file( directory.PathStr() + wxS( "/" ) + aName, wxS( "wb" ) );
        BOOST_REQUIRE( file.Write( header + aRecords ) );
    };

    write( wxS( "child.SchDoc" ), wxEmptyString );
    write( wxS( "top.SchDoc" ),
           wxS( "|RECORD=15|LOCATION.X=400|LOCATION.Y=500|XSIZE=100|YSIZE=100|UNIQUEID=BBBBBBBB\n"
                "|RECORD=33|OWNERINDEX=1|TEXT=child.SchDoc|LOCATION.X=400|LOCATION.Y=390\n"
                "|RECORD=16|OWNERINDEX=1|SIDE=0|DISTANCEFROMTOP=5|NAME=SFP1|HARNESSTYPE=SFP\n"
                "|RECORD=18|LOCATION.X=200|LOCATION.Y=450|WIDTH=100|HEIGHT=10|STYLE=3|NAME=SFP1|HARNESSTYPE=SFP\n"
                "|RECORD=218|LOCATIONCOUNT=2|X1=300|Y1=450|X2=350|Y2=450\n"
                "|RECORD=218|LOCATIONCOUNT=2|X1=350|Y1=450|X2=400|Y2=450\n"
                "|RECORD=25|LOCATION.X=320|LOCATION.Y=450|TEXT=SFP1\n" ) );

    SCH_IO_ALTIUM plugin;
    SCH_SHEET*    root = plugin.LoadSchematicFile( directory.PathStr() + wxS( "/top.SchDoc" ), &m_schematic );
    BOOST_REQUIRE( root );

    std::vector<wxString> labels;

    for( SCH_ITEM* item : root->GetScreen()->Items().OfType( SCH_LABEL_T ) )
        labels.push_back( static_cast<SCH_LABEL*>( item )->GetText() );

    BOOST_REQUIRE_EQUAL( labels.size(), 1 );
    BOOST_CHECK_EQUAL( labels.front(), wxString( wxS( "SFP1{SFP}" ) ) );
}


// The sheets' pins have one name, so their nets are told apart by a suffix, which followed the identifiers each import
// makes anew: /Input and /Input_1 changed places from one import of the file to the next (#1272)
BOOST_AUTO_TEST_CASE( LikeNamedSheetPinNetsAreNumberedAlikeOnEveryImport )
{
    // The top sheet without its channels' file: only the sheet pins name the nets
    KI_TEST::SCOPED_TEMP_DIR directory( "altium-like-named-pins" );
    const wxString           top = directory.PathStr() + wxS( "/Repeated_Schematic.SchDoc" );
    BOOST_REQUIRE( wxCopyFile( issue24861DataFile( wxT( "Repeated_Schematic.SchDoc" ) ), top ) );

    auto netsOfConnector = [&]()
    {
        ALTIUM_SCH_IMPORT_FIXTURE fixture;
        SCH_IO_ALTIUM             plugin;
        BOOST_REQUIRE( plugin.LoadSchematicFile( top, &fixture.m_schematic ) );

        fixture.m_schematic.RefreshHierarchy();
        SCH_SHEET_LIST sheets = fixture.m_schematic.BuildSheetListSortedByPageNumbers();
        fixture.m_schematic.ConnectionGraph()->Recalculate( sheets, true );

        std::map<wxString, wxString> nets;

        for( const SCH_SHEET_PATH& path : sheets )
        {
            for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
            {
                SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                if( symbol->GetRef( &path ) != wxS( "CON1" ) )
                    continue;

                for( SCH_PIN* pin : symbol->GetPins( &path ) )
                {
                    if( SCH_CONNECTION* connection = pin->Connection( &path ) )
                        nets[pin->GetNumber()] = connection->Name();
                }
            }
        }

        return nets;
    };

    const std::map<wxString, wxString> first = netsOfConnector();
    BOOST_REQUIRE_GE( first.size(), 3 );

    for( int ii = 0; ii < 12; ++ii )
        BOOST_REQUIRE( netsOfConnector() == first );
}


// A part with a wire of its own, which the names given sit on
static void addNamedPart( ALTIUM_TEXT_SHEET& aSheet, const wxString& aReference, int aY,
                          const std::function<void( ALTIUM_TEXT_SHEET&, int, int )>& aName )
{
    aSheet.Part( aReference, 300, aY );
    aSheet.Wire( 100, aY, 300, aY );
    aName( aSheet, 100, aY );
}


// Altium ignores case in net names: what it takes for one net is one net here, with one spelling (#1349)
BOOST_AUTO_TEST_CASE( AltiumNamesWhichDifferInCaseAreOneNet )
{
    auto label = []( const wxString& aName )
    {
        return [aName]( ALTIUM_TEXT_SHEET& aSheet, int aX, int aY )
        {
            aSheet.Label( aName, aX, aY );
        };
    };
    auto port = []( const wxString& aName )
    {
        return [aName]( ALTIUM_TEXT_SHEET& aSheet, int aX, int aY )
        {
            aSheet.Port( aName, aX - 50, aY );
        };
    };
    auto power = []( const wxString& aName )
    {
        return [aName]( ALTIUM_TEXT_SHEET& aSheet, int aX, int aY )
        {
            aSheet.Power( aName, aX, aY );
        };
    };

    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];
    int                                   y = 100;

    auto part = [&]( const wxString& aReference, const std::function<void( ALTIUM_TEXT_SHEET&, int, int )>& aName )
    {
        addNamedPart( top, aReference, y += 20, aName );
    };

    // Altium's order: a net label's spelling, a power port's, a sheet entry's, a port's
    // labels: the most frequent spelling
    part( wxS( "R1" ), label( wxS( "LOC" ) ) );
    part( wxS( "R2" ), label( wxS( "Loc" ) ) );
    part( wxS( "R3" ), label( wxS( "Loc" ) ) );
    // ports, and a port against labels, which Altium keeps apart
    part( wxS( "R4" ), port( wxS( "GBL" ) ) );
    part( wxS( "R5" ), port( wxS( "Gbl" ) ) );
    part( wxS( "R6" ), port( wxS( "Lab" ) ) );
    part( wxS( "R7" ), label( wxS( "LAB" ) ) );
    part( wxS( "R8" ), label( wxS( "LAB" ) ) );
    // power objects, and a label against them
    part( wxS( "R9" ), power( wxS( "Pwr" ) ) );
    part( wxS( "R10" ), power( wxS( "PWR" ) ) );
    part( wxS( "R11" ), label( wxS( "pwr" ) ) );
    // a bus's members
    top.Bus( 600, 100, 700, 100 );
    top.Label( wxS( "D[0..1]" ), 600, 100 );
    part( wxS( "R12" ), label( wxS( "d0" ) ) );
    part( wxS( "R13" ), label( wxS( "d0" ) ) );
    part( wxS( "R14" ), label( wxS( "D0" ) ) );
    // a sheet entry against the port below it, which it goes before
    top.Sheet( wxS( "kid.SchDoc" ), 500, 600, wxS( "Sig" ) );
    top.Part( wxS( "R15" ), 400, 550 );
    top.Wire( 400, 550, 500, 550 );

    ALTIUM_TEXT_SHEET& kid = sheets[wxS( "kid.SchDoc" )];

    kid.Part( wxS( "R16" ), 300, 100 );
    kid.Wire( 100, 100, 300, 100 );
    kid.Port( wxS( "SIG" ), 50, 100 );
    // a label of another sheet is another net
    addNamedPart( kid, wxS( "R17" ), 200, label( wxS( "loc" ) ) );

    WX_STRING_REPORTER           reporter;
    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets, &reporter );

    auto checkOneNet = [&]( std::initializer_list<const char*> aReferences, const wxString& aName )
    {
        for( const char* reference : aReferences )
        {
            const wxString net = nets[wxString::FromUTF8( reference )];

            BOOST_CHECK_MESSAGE( net.AfterLast( '/' ) == aName, reference << " is on " << net << ", not " << aName );
            BOOST_CHECK_EQUAL( net, nets[wxString::FromUTF8( *aReferences.begin() )] );
        }
    };

    checkOneNet( { "R1", "R2", "R3" }, wxS( "Loc" ) );
    checkOneNet( { "R4", "R5" }, wxS( "GBL" ) );
    checkOneNet( { "R7", "R8" }, wxS( "LAB" ) );
    BOOST_CHECK_NE( nets[wxS( "R6" )], nets[wxS( "R7" )] );
    checkOneNet( { "R9", "R10", "R11" }, wxS( "pwr" ) );
    // two "d0" against "D0" and the bus "D[0..1]" are a tie, which the first in order wins
    checkOneNet( { "R12", "R13", "R14" }, wxS( "D0" ) );
    BOOST_CHECK_EQUAL( nets[wxS( "R15" )], nets[wxS( "R16" )] );
    BOOST_CHECK_EQUAL( nets[wxS( "R15" )].AfterLast( '/' ), wxS( "Sig" ) );

    // with the project's option, a power port's spelling goes before a net label's
    std::map<wxString, wxString> optionNets = importedPinNets( m_settingsManager, 2, sheets, nullptr, nullptr, true );
    BOOST_CHECK_EQUAL( optionNets[wxS( "R11" )].AfterLast( '/' ), wxS( "PWR" ) );
    BOOST_CHECK_EQUAL( optionNets[wxS( "R7" )].AfterLast( '/' ), wxS( "LAB" ) );
    BOOST_CHECK_EQUAL( nets[wxS( "R17" )].AfterLast( '/' ), wxS( "loc" ) );
    BOOST_CHECK_NE( nets[wxS( "R17" )], nets[wxS( "R1" )] );

    for( const char* names :
         { "\"LOC\", \"Loc\"", "\"GBL\", \"Gbl\"", "\"SIG\", \"Sig\"", "\"PWR\", \"Pwr\", \"pwr\"", "\"D\", \"d\"" } )
    {
        BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( names ), names << " in " << reporter.GetMessages() );
    }
}


// With the Global scope labels join across sheets, and with it and the Flat scope ports do, whatever their case (#1349)
BOOST_AUTO_TEST_CASE( AltiumNamesJoinAcrossSheetsWhateverTheirCase )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;

    for( const auto& [file, reference, name] : { std::make_tuple( wxS( "a.SchDoc" ), wxS( "R1" ), wxS( "Net" ) ),
                                                 std::make_tuple( wxS( "b.SchDoc" ), wxS( "R2" ), wxS( "NET" ) ) } )
    {
        sheets[file].Part( reference, 300, 400 );
        sheets[file].Wire( 100, 400, 300, 400 );
        sheets[file].Label( name, 100, 400 );
    }

    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 3, sheets );
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )], nets[wxS( "R2" )] );

    nets = importedPinNets( m_settingsManager, 2, sheets );
    BOOST_CHECK_NE( nets[wxS( "R1" )], nets[wxS( "R2" )] );
    // and keep their own spellings, as they are two nets
    BOOST_CHECK_EQUAL( nets[wxS( "R1" )].AfterLast( '/' ), wxS( "Net" ) );
    BOOST_CHECK_EQUAL( nets[wxS( "R2" )].AfterLast( '/' ), wxS( "NET" ) );
}


// A harness's type and entries are one whatever their case: here the sheet below names the entry "a" as "A" and the
// type "Harness" as "HARNESS" (#1349)
BOOST_AUTO_TEST_CASE( AltiumHarnessNamesDifferInCaseAlone )
{
    const wxString root = wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/altium_net_case_harness/" );

    SCH_IO_ALTIUM      plugin;
    WX_STRING_REPORTER reporter;

    plugin.SetReporter( &reporter );
    BOOST_REQUIRE( plugin.LoadSchematicFile( root + wxS( "hierarchical_schematic_top.SchDoc" ), &m_schematic ) );
    m_schematic.RefreshHierarchy();

    std::set<wxString> types;

    for( const std::shared_ptr<BUS_ALIAS>& alias : m_schematic.GetAllBusAliases() )
    {
        types.insert( alias->GetName() );

        for( const wxString& member : alias->Members() )
            // "a" and "A" are a tie, which the first in order wins, as "HARNESS" does
            BOOST_CHECK_MESSAGE( member == wxS( "A" ) || member == wxS( "b" ) || member == wxS( "c" ),
                                 alias->GetName() + wxS( " has " ) + member );
    }

    BOOST_CHECK_EQUAL( types.size(), 1 );
    BOOST_CHECK( types.contains( wxS( "HARNESS" ) ) );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "\"A\", \"a\"" ) ), reporter.GetMessages() );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "\"HARNESS\", \"Harness\"" ) ), reporter.GetMessages() );
}


// An import appended to a schematic takes the names which that had, and leaves them as they were; the sheet appended
// to is one with what is imported (#1349)
BOOST_AUTO_TEST_CASE( AltiumAppendKeepsTheNamesWhichWereThere )
{
    SCH_SHEET*  host = new SCH_SHEET( &m_schematic );
    SCH_SCREEN* screen = new SCH_SCREEN( &m_schematic );
    host->SetScreen( screen );
    m_schematic.SetTopLevelSheets( { host } );

    // two nets there, which differ in case alone
    SCH_GLOBALLABEL* mine = new SCH_GLOBALLABEL( VECTOR2I( 0, 0 ), wxS( "Net" ) );
    SCH_GLOBALLABEL* other = new SCH_GLOBALLABEL( VECTOR2I( 0, schIUScale.MilsToIU( 500 ) ), wxS( "NET" ) );
    screen->Append( mine );
    screen->Append( other );

    std::shared_ptr<BUS_ALIAS> alias = std::make_shared<BUS_ALIAS>();
    alias->SetName( wxS( "harness" ) );
    alias->AddMember( wxS( "a" ) );
    m_schematic.AddBusAlias( alias );

    ALTIUM_TEXT_SHEET sheet;

    // the imported spellings, among them the one the schematic's first label does not have
    addNamedPart( sheet, wxS( "R1" ), 100,
                  []( ALTIUM_TEXT_SHEET& aSheet, int aX, int aY )
                  {
                      aSheet.Label( wxS( "net" ), aX, aY );
                  } );
    addNamedPart( sheet, wxS( "R2" ), 200,
                  []( ALTIUM_TEXT_SHEET& aSheet, int aX, int aY )
                  {
                      aSheet.Label( wxS( "net" ), aX, aY );
                  } );

    KI_TEST::SCOPED_TEMP_DIR directory( "altium-net-case-append" );
    const wxString           path = directory.PathStr() + wxS( "/append.SchDoc" );
    sheet.Write( path );

    SCH_IO_ALTIUM      plugin;
    WX_STRING_REPORTER reporter;

    plugin.SetReporter( &reporter );
    BOOST_REQUIRE( plugin.LoadSchematicFile( path, &m_schematic, host ) );

    std::set<wxString> labels;

    for( SCH_ITEM* item : screen->Items().OfType( SCH_LABEL_T ) )
        labels.insert( static_cast<SCH_LABEL*>( item )->GetText() );

    // of the two spellings which were there, the first in order
    BOOST_CHECK( labels == std::set<wxString>{ wxS( "NET" ) } );
    BOOST_CHECK_EQUAL( mine->GetText(), wxS( "Net" ) );
    BOOST_CHECK_EQUAL( other->GetText(), wxS( "NET" ) );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "It is written \"NET\"" ) ), reporter.GetMessages() );

    // and the harness type and entry which were there
    const wxString root = wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() + "/altium_net_case_harness/" );

    BOOST_REQUIRE( plugin.LoadSchematicFile( root + wxS( "hierarchical_schematic_top.SchDoc" ), &m_schematic, host ) );

    const auto& aliases = m_schematic.GetAllBusAliases();

    BOOST_REQUIRE_EQUAL( aliases.size(), 1 );
    BOOST_CHECK_EQUAL( aliases.front()->GetName(), wxS( "harness" ) );
    BOOST_CHECK( aliases.front()->Members() == std::vector<wxString>( { wxS( "a" ), wxS( "b" ), wxS( "c" ) } ) );
}


// A net label of a harness's member takes the entry's spelling, with the harness's name or without one, as KiCad joins
// it to the harness by that alone (#1349)
BOOST_AUTO_TEST_CASE( AltiumHarnessMemberLabelsTakeTheEntrysSpelling )
{
    std::map<wxString, ALTIUM_TEXT_SHEET> sheets;
    ALTIUM_TEXT_SHEET&                    top = sheets[wxS( "top.SchDoc" )];

    // a named harness "h" of type T, and one of type U without a name
    top.Harness( wxS( "T" ), wxS( "a" ), 300, 500 );
    top.Bus( 350, 450, 450, 450 );
    top.Label( wxS( "h" ), 400, 450 );
    top.Harness( wxS( "U" ), wxS( "b" ), 300, 300 );
    top.Bus( 350, 250, 450, 250 );

    const auto part = [&]( const wxString& aReference, int aY, const wxString& aLabel )
    {
        addNamedPart( top, aReference, aY,
                      [&]( ALTIUM_TEXT_SHEET& aSheet, int aX, int aAt )
                      {
                          aSheet.Label( aLabel, aX, aAt );
                      } );
    };

    part( wxS( "R1" ), 600, wxS( "h.A" ) );
    part( wxS( "R2" ), 620, wxS( "B" ) );

    WX_STRING_REPORTER           reporter;
    std::map<wxString, wxString> nets = importedPinNets( m_settingsManager, 2, sheets, &reporter );

    BOOST_CHECK_EQUAL( nets[wxS( "R1" )].AfterLast( '/' ), wxS( "h.a" ) );
    BOOST_CHECK_EQUAL( nets[wxS( "R2" )].AfterLast( '/' ), wxS( "b" ) );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "\"h.A\"" ) ), reporter.GetMessages() );
}


// Without a project, a net label's spelling goes before a power port's, as with a project's option off (#1349)
BOOST_AUTO_TEST_CASE( AltiumNetLabelNamesBeforePowerPortWithoutProject )
{
    ALTIUM_TEXT_SHEET sheet;

    sheet.Part( wxS( "R1" ), 300, 100 );
    sheet.Wire( 100, 100, 300, 100 );
    sheet.Power( wxS( "PWR" ), 100, 100 );
    sheet.Label( wxS( "pwr" ), 200, 100 );

    KI_TEST::SCOPED_TEMP_DIR directory( "altium-net-case-order" );
    const wxString           path = directory.PathStr() + wxS( "/order.SchDoc" );
    sheet.Write( path );

    SCH_IO_ALTIUM plugin;
    BOOST_REQUIRE( plugin.LoadSchematicFile( path, &m_schematic ) );
    m_schematic.RefreshHierarchy();

    BOOST_CHECK_EQUAL( partPinNets( m_schematic )[wxS( "R1" )].AfterLast( '/' ), wxS( "pwr" ) );
}


// A part of each ComponentKind, in the field Altium 21.7.2 writes it in, and of the kinds as earlier exports of ours
// wrote them, in all three: in the parts list and on the board as Altium's parts list and netlist have it (#1355)
BOOST_AUTO_TEST_CASE( EachComponentKindComesInAsAltiumHasIt )
{
    struct ROW
    {
        const char* m_fields;
        bool        m_isInPartsList;
        bool        m_isOnBoard;
        bool        m_namesFootprint = false;
    };

    const std::vector<ROW> rows = {
        { "", true, true },
        { "|COMPONENTKIND=1", true, true },
        { "|COMPONENTKIND=2", false, false },
        { "|COMPONENTKIND=2", false, true, true }, // a logo on the board
        { "|COMPONENTKIND=3", true, true },
        { "|COMPONENTKIND=4", false, true },
        { "|COMPONENTKINDVERSION2=5", false, true },
        { "|COMPONENTKINDVERSION3=6", true, true },
        { "|COMPONENTKIND=1|COMPONENTKINDVERSION2=1|COMPONENTKINDVERSION3=1", true, true },
        { "|COMPONENTKIND=2|COMPONENTKINDVERSION2=2|COMPONENTKINDVERSION3=2", false, false },
        { "|COMPONENTKIND=3|COMPONENTKINDVERSION2=3|COMPONENTKINDVERSION3=3", true, true },
        { "|COMPONENTKIND=4|COMPONENTKINDVERSION2=4|COMPONENTKINDVERSION3=4", false, true },
    };

    wxString text = wxS( "|HEADER=Protel for Windows - Schematic Capture Ascii File Version 5.0|WEIGHT=1\n"
                         "|RECORD=31|FONTIDCOUNT=1|SIZE1=10|FONTNAME1=Times New Roman|USECUSTOMSHEET=T"
                         "|CUSTOMX=1000|CUSTOMY=800|SHEETSTYLE=0|SYSTEMFONT=1\n" );

    // Each part is its component record, its designator and, where it names a footprint, its implementation list and
    // implementation, after the sheet's record, which is record 0
    size_t record = 1;

    for( size_t i = 0; i < rows.size(); i++ )
    {
        const int x = 100 + 60 * static_cast<int>( i );

        text << wxString::Format( wxS( "|RECORD=1|LIBREFERENCE=Kind%zu|PARTCOUNT=2|DISPLAYMODECOUNT=1"
                                       "|CURRENTPARTID=1|LOCATION.X=%d|LOCATION.Y=400%s\n" ),
                                  i, x, rows[i].m_fields );
        text << wxString::Format( wxS( "|RECORD=34|OWNERINDEX=%zu|OWNERPARTID=-1|NAME=Designator|TEXT=R%zu"
                                       "|LOCATION.X=%d|LOCATION.Y=420|FONTID=1\n" ),
                                  record, i, x );

        if( rows[i].m_namesFootprint )
        {
            text << wxString::Format( wxS( "|RECORD=44|OWNERINDEX=%zu\n" ), record );
            text << wxString::Format( wxS( "|RECORD=45|OWNERINDEX=%zu|MODELNAME=0603|MODELTYPE=PCBLIB|ISCURRENT=T\n" ),
                                      record + 2 );
            record += 2;
        }

        record += 2;
    }

    KI_TEST::SCOPED_TEMP_DIR directory( "altium-component-kinds" );
    const wxString           sheet = directory.PathStr() + wxS( "/kinds.SchDoc" );

    {
        wxFFile file( sheet, wxS( "wb" ) );
        BOOST_REQUIRE( file.Write( text ) );
    }

    SCH_IO_ALTIUM plugin;
    SCH_SHEET*    root = plugin.LoadSchematicFile( sheet, &m_schematic );
    BOOST_REQUIRE( root );
    m_schematic.RefreshHierarchy();

    size_t found = 0;

    for( const SCH_SHEET_PATH& path : m_schematic.Hierarchy() )
    {
        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );
            long              row = 0;
            BOOST_REQUIRE( symbol->GetRef( &path, false ).Mid( 1 ).ToLong( &row ) );
            found++;

            BOOST_TEST_CONTEXT( "part of " << rows.at( row ).m_fields )
            {
                BOOST_CHECK_EQUAL( !symbol->GetExcludedFromBOM(), rows.at( row ).m_isInPartsList );
                BOOST_CHECK_EQUAL( !symbol->GetExcludedFromBoard(), rows.at( row ).m_isOnBoard );
            }
        }
    }

    BOOST_CHECK_EQUAL( found, rows.size() );
}


BOOST_AUTO_TEST_SUITE_END()
