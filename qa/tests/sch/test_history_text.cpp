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
 * @file
 * The schematic's local-history saver keeps a text per sheet and formats only the sheets that changed.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <schematic_utils/schematic_file_util.h>

#include <chrono>
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <io/kicad/kicad_io_utils.h>
#include <local_history.h>
#include <pgm_base.h>
#include <richio.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <schematic.h>
#include <settings/common_settings.h>
#include <settings/settings_manager.h>

#include <git2.h>

#include <wx/ffile.h>
#include <wx/filename.h>


BOOST_AUTO_TEST_SUITE( SchHistoryText )


namespace
{
/// The text of a handed-over file: its pieces, joined.  Asking a piece for its text is what the commit task does.
std::string joinPieces( const HISTORY_FILE_DATA& aEntry )
{
    std::string text;

    for( const HISTORY_PIECE& piece : aEntry.pieces )
        text += piece.Get();

    return text;
}


struct HISTORY_TEXT_FIXTURE
{
    HISTORY_TEXT_FIXTURE()
    {
        m_commonSettings = Pgm().GetCommonSettings();
        m_wasBackupEnabled = m_commonSettings->m_Backup.enabled;
        m_backupFormat = m_commonSettings->m_Backup.format;
        m_commonSettings->m_Backup.enabled = true;
        m_commonSettings->m_Backup.format = BACKUP_FORMAT::INCREMENTAL;
    }

    ~HISTORY_TEXT_FIXTURE()
    {
        m_commonSettings->m_Backup.enabled = m_wasBackupEnabled;
        m_commonSettings->m_Backup.format = m_backupFormat;
    }

    void load( const wxString& aDemo )
    {
        KI_TEST::LoadSchematic( m_settings, wxS( "../../../demos/" ) + aDemo, m_schematic );
        m_history.clear();
        m_schematic->RefreshHierarchy();
    }

    wxString projectPath() const { return m_schematic->Project().GetProjectPath(); }

    /// Each screen once, in hierarchy order, with the number of sheet paths that use it.
    std::vector<std::pair<SCH_SCREEN*, int>> screens() const
    {
        std::vector<std::pair<SCH_SCREEN*, int>> result;

        for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
        {
            auto found = std::find_if( result.begin(), result.end(),
                                       [&]( const auto& aPair )
                                       {
                                           return aPair.first == path.LastScreen();
                                       } );

            if( found == result.end() )
                result.emplace_back( path.LastScreen(), 1 );
            else
                ++found->second;
        }

        return result;
    }

    wxString relativePath( const SCH_SCREEN* aScreen ) const
    {
        wxFileName name = m_schematic->Project().AbsolutePath( aScreen->GetFileName() );
        name.MakeRelativeTo( projectPath() );
        return name.GetFullPath();
    }

    /// The format of a screen as the file writer would make it now.
    std::string freshText( SCH_SCREEN* aScreen ) const
    {
        for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
        {
            if( path.LastScreen() != aScreen )
                continue;

            SCH_IO_KICAD_SEXPR pi;
            STRING_FORMATTER   formatter;
            pi.FormatSchematicToFormatter( &formatter, path.Last(), m_schematic.get() );
            return formatter.GetString();
        }

        return std::string();
    }

    /// Run the saver as the history does, and apply what it hands over to the history's files.
    HISTORY_SAVER_RESULT save( std::vector<wxString>* aHandedOver = nullptr )
    {
        std::vector<HISTORY_FILE_DATA> fileData;
        HISTORY_SAVER_RESULT           result = m_schematic->SaveToHistory( projectPath(), fileData, false );

        for( const HISTORY_FILE_DATA& entry : fileData )
        {
            BOOST_CHECK( entry.content.empty() );
            BOOST_CHECK( entry.prettify );

            m_history[entry.relativePath] = joinPieces( entry );

            // The history kept it
            if( entry.onStored )
                entry.onStored();

            if( aHandedOver )
                aHandedOver->push_back( entry.relativePath );
        }

        if( result == HISTORY_SAVER_RESULT::NothingToSave )
            BOOST_CHECK( fileData.empty() );

        return result;
    }

    /// Every sheet file the history holds is a fresh format of that sheet, byte for byte.
    void checkHistoryEqualsFreshFormat()
    {
        for( const auto& [screen, uses] : screens() )
        {
            auto found = m_history.find( relativePath( screen ) );

            BOOST_REQUIRE_MESSAGE( found != m_history.end(), "no text for " << relativePath( screen ) );
            BOOST_CHECK_MESSAGE( found->second == freshText( screen ),
                                 "kept text differs from a fresh format of " << relativePath( screen ) );
        }
    }

    /// Change the first symbol of a screen the way an edit would, and mark the screen modified.
    void moveFirstSymbol( SCH_SCREEN* aScreen )
    {
        for( SCH_ITEM* item : aScreen->Items().OfType( SCH_SYMBOL_T ) )
        {
            aScreen->Remove( item );
            item->Move( VECTOR2I( schIUScale.MilsToIU( 100 ), 0 ) );
            aScreen->Append( item );
            aScreen->SetContentModified();
            return;
        }

        BOOST_FAIL( "no symbol on " << aScreen->GetFileName() );
    }

    SETTINGS_MANAGER                m_settings;
    std::unique_ptr<SCHEMATIC>      m_schematic;
    std::map<wxString, std::string> m_history; ///< Relative path to the text the history holds
    COMMON_SETTINGS*                m_commonSettings = nullptr;
    bool                            m_wasBackupEnabled = false;
    BACKUP_FORMAT                   m_backupFormat = BACKUP_FORMAT::INCREMENTAL;
};
} // namespace


BOOST_FIXTURE_TEST_CASE( FirstHandOverIsEverySheetAndEqualsFreshFormat, HISTORY_TEXT_FIXTURE )
{
    for( const wxString& demo : { wxS( "complex_hierarchy/complex_hierarchy" ),
                                  wxS( "jetson-agx-thor-baseboard/jetson-agx-thor-baseboard" ) } )
    {
        load( demo );

        const size_t          sheetCount = screens().size();
        std::vector<wxString> handedOver;

        BOOST_CHECK( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
        BOOST_CHECK_EQUAL( handedOver.size(), sheetCount );
        BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), sheetCount );
        checkHistoryEqualsFreshFormat();
    }
}


BOOST_FIXTURE_TEST_CASE( UnchangedHierarchyHasNothingToSave, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "complex_hierarchy/complex_hierarchy" ) );

    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );

    const size_t formatted = m_schematic->GetHistorySheetsFormatted();

    for( int round = 0; round < 3; ++round )
        BOOST_CHECK( save() == HISTORY_SAVER_RESULT::NothingToSave );

    BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), formatted );

    // A sheet marked unmodified, as a save does, is still the same text
    for( const auto& [screen, uses] : screens() )
        screen->SetContentModified( false );

    BOOST_CHECK( save() == HISTORY_SAVER_RESULT::NothingToSave );
    checkHistoryEqualsFreshFormat();
}


BOOST_FIXTURE_TEST_CASE( AnEditOnOneSheetFormatsThatSheetOnly, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "jetson-agx-thor-baseboard/jetson-agx-thor-baseboard" ) );

    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );

    int edited = 0;

    for( const auto& [screen, uses] : screens() )
    {
        const std::string before = m_history[relativePath( screen )];
        const size_t      formattedBefore = m_schematic->GetHistorySheetsFormatted();

        moveFirstSymbol( screen );

        std::vector<wxString> handedOver;
        BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );

        BOOST_REQUIRE_EQUAL( handedOver.size(), 1u );
        BOOST_CHECK( handedOver[0] == relativePath( screen ) );
        BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), formattedBefore + 1 );
        BOOST_CHECK( m_history[relativePath( screen )] != before );
        checkHistoryEqualsFreshFormat();

        BOOST_CHECK( save() == HISTORY_SAVER_RESULT::NothingToSave );
        ++edited;
    }

    BOOST_CHECK( edited > 1 );
}


BOOST_FIXTURE_TEST_CASE( ASharedSheetIsOneFile, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "complex_hierarchy/complex_hierarchy" ) );

    SCH_SCREEN* shared = nullptr;

    for( const auto& [screen, uses] : screens() )
    {
        if( uses > 1 )
            shared = screen;
    }

    BOOST_REQUIRE_MESSAGE( shared, "the demo has no sheet used more than once" );

    // The first hand-over has one entry for the file, not one for each sheet using it
    std::vector<wxString> handedOver;
    BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
    BOOST_CHECK_EQUAL( std::count( handedOver.begin(), handedOver.end(), relativePath( shared ) ), 1 );
    BOOST_CHECK_EQUAL( handedOver.size(), screens().size() );

    const size_t formattedBefore = m_schematic->GetHistorySheetsFormatted();

    moveFirstSymbol( shared );

    handedOver.clear();
    BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
    BOOST_REQUIRE_EQUAL( handedOver.size(), 1u );
    BOOST_CHECK( handedOver[0] == relativePath( shared ) );
    BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), formattedBefore + 1 );
    checkHistoryEqualsFreshFormat();

    // An edit on a sheet that uses the shared one is the parent's own change
    for( const auto& [screen, uses] : screens() )
    {
        if( screen == shared )
            continue;

        moveFirstSymbol( screen );
        handedOver.clear();
        BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
        BOOST_CHECK_EQUAL( handedOver.size(), 1u );
        checkHistoryEqualsFreshFormat();
    }
}


BOOST_FIXTURE_TEST_CASE( TextTheCommitTaskDidNotTakeIsHandedOverAgain, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "complex_hierarchy/complex_hierarchy" ) );

    // A cycle dropped before the commit task ran, as when another saver is not ready: nothing asks for the pieces
    std::vector<HISTORY_FILE_DATA> dropped;
    BOOST_REQUIRE( m_schematic->SaveToHistory( projectPath(), dropped, false ) == HISTORY_SAVER_RESULT::Produced );
    const size_t formatted = m_schematic->GetHistorySheetsFormatted();
    dropped.clear();

    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );
    BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), formatted );
    checkHistoryEqualsFreshFormat();
    BOOST_CHECK( save() == HISTORY_SAVER_RESULT::NothingToSave );

    // The same when the sheet changed after the dropped cycle: only the new text is formatted
    moveFirstSymbol( screens().front().first );

    std::vector<HISTORY_FILE_DATA> secondDropped;
    BOOST_REQUIRE( m_schematic->SaveToHistory( projectPath(), secondDropped, false )
                   == HISTORY_SAVER_RESULT::Produced );
    secondDropped.clear();

    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );
    BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), formatted + 1 );
    checkHistoryEqualsFreshFormat();
}


BOOST_FIXTURE_TEST_CASE( ChangesThatDoNotSetTheModifiedFlagAreSeen, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "complex_hierarchy/complex_hierarchy" ) );
    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );

    SCH_SCREEN* screen = screens().front().first;

    // An item added and removed with no flag, as a load-time cleanup or a commit that skips it does
    auto text = new SCH_TEXT( VECTOR2I( 0, 0 ), wxS( "history probe" ) );
    screen->Append( text );

    std::vector<wxString> handedOver;
    BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
    BOOST_CHECK_EQUAL( handedOver.size(), 1u );
    BOOST_CHECK( m_history[relativePath( screen )].find( "history probe" ) != std::string::npos );
    checkHistoryEqualsFreshFormat();

    screen->Remove( text );
    handedOver.clear();
    BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
    BOOST_CHECK( m_history[relativePath( screen )].find( "history probe" ) == std::string::npos );
    checkHistoryEqualsFreshFormat();
    delete text;

    // An in-place change announced only by the stamp (an undo of an item on a screen not on display)
    for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
    {
        item->Move( VECTOR2I( schIUScale.MilsToIU( 50 ), 0 ) );
        break;
    }

    BOOST_CHECK( save() == HISTORY_SAVER_RESULT::NothingToSave ); // nothing announced it: the contract is the stamp

    screen->NoteContentChanged();
    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );
    checkHistoryEqualsFreshFormat();
}


BOOST_FIXTURE_TEST_CASE( AChangeOfHierarchyFormatsEverySheet, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "complex_hierarchy/complex_hierarchy" ) );
    BOOST_REQUIRE( save() == HISTORY_SAVER_RESULT::Produced );

    const size_t formattedBefore = m_schematic->GetHistorySheetsFormatted();

    // The name of a sheet is part of every instance path's text
    for( const SCH_SHEET_PATH& path : m_schematic->Hierarchy() )
    {
        if( path.Last() != &m_schematic->Root() && path.size() > 1 )
        {
            path.Last()->SetName( path.Last()->GetName() + wxS( "_renamed" ) );
            break;
        }
    }

    std::vector<wxString> handedOver;
    BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
    BOOST_CHECK_EQUAL( handedOver.size(), screens().size() );
    BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), formattedBefore + screens().size() );
    checkHistoryEqualsFreshFormat();
}


BOOST_FIXTURE_TEST_CASE( ZipModeHandsOverEachModifiedSheetEveryCycle, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "complex_hierarchy/complex_hierarchy" ) );
    m_commonSettings->m_Backup.format = BACKUP_FORMAT::ZIP;

    for( const auto& [screen, uses] : screens() )
        screen->SetContentModified( false );

    BOOST_CHECK( save() == HISTORY_SAVER_RESULT::NothingToSave );

    SCH_SCREEN* screen = screens().front().first;
    moveFirstSymbol( screen );

    // The recovery file is written each cycle while the sheet is modified, from the kept text
    for( int cycle = 0; cycle < 3; ++cycle )
    {
        std::vector<wxString> handedOver;
        BOOST_REQUIRE( save( &handedOver ) == HISTORY_SAVER_RESULT::Produced );
        BOOST_CHECK_EQUAL( handedOver.size(), 1u );
        BOOST_CHECK_EQUAL( m_schematic->GetHistorySheetsFormatted(), 1u );
        BOOST_CHECK( m_history[relativePath( screen )] == freshText( screen ) );
    }
}


/**
 * The saver against the real commit task on the pool thread: what the history commits is a fresh format, an unchanged
 * schematic commits nothing the second time, and an edit commits the new text.
 */
BOOST_AUTO_TEST_CASE( TheCommitTaskTakesTheKeptText )
{
    git_libgit2_init();

    {
        COMMON_SETTINGS* common = Pgm().GetCommonSettings();
        const bool       wasEnabled = common->m_Backup.enabled;
        const auto       format = common->m_Backup.format;

        common->m_Backup.enabled = true;
        common->m_Backup.format = BACKUP_FORMAT::INCREMENTAL;

        KI_TEST::SCOPED_TEMP_DIR directory( wxS( "kicad_qa_sch_history_text" ) );
        const wxString&          path = directory.PathStr();

        wxFFile projectFile( path + wxFileName::GetPathSeparator() + wxS( "h.kicad_pro" ), wxS( "wb" ) );
        BOOST_REQUIRE( projectFile.IsOpened() );
        projectFile.Write( wxS( "{}\n" ) );
        projectFile.Close();

        SETTINGS_MANAGER settings;
        settings.LoadProject( ( path + wxFileName::GetPathSeparator() + wxS( "h.kicad_pro" ) ).ToStdString() );

        auto schematic = std::make_unique<SCHEMATIC>( nullptr );
        schematic->SetProject( &settings.Prj() );
        schematic->CreateDefaultScreens();

        SCH_SHEET*  sheet = schematic->GetTopLevelSheets().front();
        SCH_SCREEN* screen = sheet->GetScreen();
        sheet->SetFileName( wxS( "h.kicad_sch" ) );
        screen->SetFileName( wxS( "h.kicad_sch" ) );
        screen->Append( new SCH_TEXT( VECTOR2I( 0, 0 ), wxS( "first" ) ) );

        const wxString projectPath = settings.Prj().GetProjectPath();

        const auto fresh = [&]()
        {
            SCH_IO_KICAD_SEXPR pi;
            STRING_FORMATTER   formatter;
            pi.FormatSchematicToFormatter( &formatter, sheet, schematic.get() );
            std::string text = formatter.GetString();
            KICAD_FORMAT::Prettify( text );
            KICAD_FORMAT::ToTextModeLineEndings( text ); // as a save writes it
            return text;
        };

        const auto committed = [&]( LOCAL_HISTORY& aHistory, const wxString& aHash )
        {
            KI_TEST::SCOPED_TEMP_DIR out( wxS( "kicad_qa_sch_history_out" ) );
            BOOST_REQUIRE(
                    aHistory.ExtractAllFilesAtCommit( projectPath, aHash, out.PathStr(), { wxS( ".kicad_sch" ) } ) );

            wxFFile file( out.PathStr() + wxFileName::GetPathSeparator() + wxS( "h.kicad_sch" ), wxS( "rb" ) );
            BOOST_REQUIRE( file.IsOpened() );
            wxString text;
            file.ReadAll( &text, wxConvUTF8 );
            return text.ToStdString( wxConvUTF8 );
        };

        LOCAL_HISTORY history;
        history.RegisterSaver(
                schematic.get(),
                [&]( const wxString& aProjectPath, std::vector<HISTORY_FILE_DATA>& aFileData, bool aMustComplete )
                {
                    return schematic->SaveToHistory( aProjectPath, aFileData, aMustComplete );
                } );

        BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ) ) );
        history.WaitForPendingSave();

        const wxString firstHead = history.GetHeadHash( projectPath );
        BOOST_REQUIRE( !firstHead.IsEmpty() );

        // The task asked for the text: an unchanged schematic hands over nothing, and the history stays where it is
        const size_t formatted = schematic->GetHistorySheetsFormatted();
        BOOST_CHECK( !history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ) ) );
        history.WaitForPendingSave();
        BOOST_CHECK( history.GetHeadHash( projectPath ) == firstHead );
        BOOST_CHECK_EQUAL( schematic->GetHistorySheetsFormatted(), formatted );

        // The text the history holds is a fresh format of the sheet, prettified as the commit does
        BOOST_CHECK( committed( history, firstHead ) == fresh() );

        screen->Append( new SCH_TEXT( VECTOR2I( 0, 100 ), wxS( "second" ) ) );
        screen->SetContentModified();

        BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ) ) );
        history.WaitForPendingSave();

        const wxString secondHead = history.GetHeadHash( projectPath );
        BOOST_CHECK( secondHead != firstHead );
        BOOST_CHECK_EQUAL( schematic->GetHistorySheetsFormatted(), formatted + 1 );
        BOOST_CHECK( committed( history, secondHead ) == fresh() );

        history.UnregisterSaver( schematic.get() );
        common->m_Backup.enabled = wasEnabled;
        common->m_Backup.format = format;
    }

    git_libgit2_shutdown();
}


/**
 * A hand-over is not a commit.  A cycle dropped after the schematic saver ran (another saver answered not ready), and a
 * commit that fails after the text was joined, leave the sheet unstored, so the saver offers it again, from the kept
 * text and without formatting it, and the next cycle commits it.
 */
BOOST_AUTO_TEST_CASE( ASheetCountsAsSavedOnlyOnceTheHistoryStoresIt )
{
    git_libgit2_init();

    {
        COMMON_SETTINGS* common = Pgm().GetCommonSettings();
        const bool       wasEnabled = common->m_Backup.enabled;
        const auto       format = common->m_Backup.format;

        common->m_Backup.enabled = true;
        common->m_Backup.format = BACKUP_FORMAT::INCREMENTAL;

        KI_TEST::SCOPED_TEMP_DIR directory( wxS( "kicad_qa_sch_history_stored" ) );
        const wxString&          path = directory.PathStr();

        wxFFile projectFile( path + wxFileName::GetPathSeparator() + wxS( "h.kicad_pro" ), wxS( "wb" ) );
        BOOST_REQUIRE( projectFile.IsOpened() );
        projectFile.Write( wxS( "{}\n" ) );
        projectFile.Close();

        SETTINGS_MANAGER settings;
        settings.LoadProject( ( path + wxFileName::GetPathSeparator() + wxS( "h.kicad_pro" ) ).ToStdString() );

        auto schematic = std::make_unique<SCHEMATIC>( nullptr );
        schematic->SetProject( &settings.Prj() );
        schematic->CreateDefaultScreens();

        SCH_SHEET*  sheet = schematic->GetTopLevelSheets().front();
        SCH_SCREEN* screen = sheet->GetScreen();
        sheet->SetFileName( wxS( "h.kicad_sch" ) );
        screen->SetFileName( wxS( "h.kicad_sch" ) );
        screen->Append( new SCH_TEXT( VECTOR2I( 0, 0 ), wxS( "first" ) ) );

        const wxString projectPath = settings.Prj().GetProjectPath();

        const auto fresh = [&]()
        {
            SCH_IO_KICAD_SEXPR pi;
            STRING_FORMATTER   formatter;
            pi.FormatSchematicToFormatter( &formatter, sheet, schematic.get() );
            std::string text = formatter.GetString();
            KICAD_FORMAT::Prettify( text );
            KICAD_FORMAT::ToTextModeLineEndings( text ); // as a save writes it
            return text;
        };

        const auto committed = [&]( LOCAL_HISTORY& aHistory, const wxString& aHash )
        {
            KI_TEST::SCOPED_TEMP_DIR out( wxS( "kicad_qa_sch_history_out" ) );
            BOOST_REQUIRE(
                    aHistory.ExtractAllFilesAtCommit( projectPath, aHash, out.PathStr(), { wxS( ".kicad_sch" ) } ) );

            wxFFile file( out.PathStr() + wxFileName::GetPathSeparator() + wxS( "h.kicad_sch" ), wxS( "rb" ) );
            BOOST_REQUIRE( file.IsOpened() );
            wxString text;
            file.ReadAll( &text, wxConvUTF8 );
            return text.ToStdString( wxConvUTF8 );
        };

        int  handedOver = 0;
        bool isOtherReady = false;
        bool isFailing = false;

        // The history asks its savers in the order of their keys, and a not-ready answer ends the cycle: the
        // schematic's saver is keyed first, so a cycle is dropped after it ran
        const char saverKeys[2] = {};

        LOCAL_HISTORY history;
        history.RegisterSaver(
                &saverKeys[0],
                [&]( const wxString& aProjectPath, std::vector<HISTORY_FILE_DATA>& aFileData, bool aMustComplete )
                {
                    const size_t         before = aFileData.size();
                    HISTORY_SAVER_RESULT result = schematic->SaveToHistory( aProjectPath, aFileData, aMustComplete );

                    if( aFileData.size() > before )
                        ++handedOver;

                    return result;
                } );
        history.RegisterSaver( &saverKeys[1],
                               [&]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                               {
                                   if( !isOtherReady )
                                       return HISTORY_SAVER_RESULT::NotReady;

                                   // A file that cannot be read fails the commit after the sheet's text was joined
                                   if( isFailing )
                                   {
                                       HISTORY_FILE_DATA missing;
                                       missing.relativePath = wxS( "missing.kicad_sch" );
                                       missing.sourcePath = path + wxS( "/no such file.kicad_sch" );
                                       aFileData.push_back( std::move( missing ) );
                                       return HISTORY_SAVER_RESULT::Produced;
                                   }

                                   return HISTORY_SAVER_RESULT::NothingToSave;
                               } );

        // Dropped after the schematic's saver ran: nothing is committed
        bool isNotReady = false;
        BOOST_CHECK(
                !history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
        history.WaitForPendingSave();
        BOOST_CHECK( isNotReady );
        BOOST_CHECK_EQUAL( handedOver, 1 );
        BOOST_CHECK( history.GetHeadHash( projectPath ).IsEmpty() );

        const size_t formatted = schematic->GetHistorySheetsFormatted();

        // Failed after the join: the sheet is not stored, and nothing is committed
        isOtherReady = true;
        isFailing = true;
        history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ), wxEmptyString, &isNotReady );
        history.WaitForPendingSave();
        BOOST_CHECK( !isNotReady );
        BOOST_CHECK_EQUAL( handedOver, 2 );
        BOOST_CHECK( history.GetHeadHash( projectPath ).IsEmpty() );

        // Offered again from the kept text, committed and stored
        isFailing = false;
        BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ) ) );
        history.WaitForPendingSave();
        BOOST_CHECK_EQUAL( handedOver, 3 );
        BOOST_CHECK_EQUAL( schematic->GetHistorySheetsFormatted(), formatted );

        const wxString head = history.GetHeadHash( projectPath );
        BOOST_REQUIRE( !head.IsEmpty() );
        BOOST_CHECK( committed( history, head ) == fresh() );

        // Stored, the unchanged sheet is not handed over again
        BOOST_CHECK( !history.RunRegisteredSaversAndCommit( projectPath, wxS( "Autosave" ) ) );
        history.WaitForPendingSave();
        BOOST_CHECK_EQUAL( handedOver, 3 );
        BOOST_CHECK( history.GetHeadHash( projectPath ) == head );

        history.UnregisterSaver( &saverKeys[0] );
        history.UnregisterSaver( &saverKeys[1] );
        common->m_Backup.enabled = wasEnabled;
        common->m_Backup.format = format;
    }

    git_libgit2_shutdown();
}


/**
 * The format time of each sheet of the largest demo schematic, for the report: three runs of every sheet, median and
 * range in milliseconds, printed with the log level "message".  It asserts only that a sheet formats.
 */
BOOST_FIXTURE_TEST_CASE( FormatTimeOfEachSheet, HISTORY_TEXT_FIXTURE )
{
    load( wxS( "jetson-agx-thor-baseboard/jetson-agx-thor-baseboard" ) );

    for( const auto& [screen, uses] : screens() )
    {
        std::vector<double> milliseconds;
        size_t              bytes = 0;

        for( int run = 0; run < 3; ++run )
        {
            const auto start = std::chrono::steady_clock::now();
            bytes = freshText( screen ).size();
            const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
            milliseconds.push_back( elapsed.count() );
        }

        std::sort( milliseconds.begin(), milliseconds.end() );
        BOOST_CHECK( bytes > 0 );
        BOOST_TEST_MESSAGE( "sheet " << relativePath( screen ).ToStdString() << ": " << bytes << " bytes, median "
                                     << milliseconds[1] << " ms, range " << milliseconds[0] << " to " << milliseconds[2]
                                     << " ms" );
    }
}


BOOST_AUTO_TEST_SUITE_END()
