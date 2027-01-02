/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <qa_utils/file_utils.h>

#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <board_history_text.h>
#include <drc/drc_item.h>
#include <local_history.h>
#include <notifications_manager.h>
#include <paths.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <netclass.h>
#include <pgm_base.h>
#include <project.h>
#include <project/net_settings.h>
#include <project/project_file.h>
#include <scoped_set_reset.h>
#include <settings/common_settings.h>
#include <settings/nested_settings.h>
#include <settings/parameters.h>
#include <settings/settings_manager.h>
#include <tool/tool_manager.h>
#include <tools/drc_tool.h>
#include <tools/pcb_selection.h>
#include <zone.h>
#include <zone_filler.h>

#include <git2.h>
#include <json_common.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <wx/app.h>
#include <wx/datetime.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>


namespace
{
// single_top handles libgit2 init in production; the QA harness does not, so tests driving
// LOCAL_HISTORY must manage it themselves.
struct LIBGIT2_SCOPE
{
    LIBGIT2_SCOPE() { git_libgit2_init(); }
    ~LIBGIT2_SCOPE() { git_libgit2_shutdown(); }
};


struct SCOPED_PGM_BACKUP_SETTINGS
{
    /**
     * @brief RAII class to ensure the PGM backup setting is set to a
     * known state during the scope.
     *
     * Users can change the backup settings within the scope at will and they will
     * be restored to the original state when the scope ends.
     */
    explicit SCOPED_PGM_BACKUP_SETTINGS() :
            m_backupReset( Pgm().GetCommonSettings()->m_Backup )
    {
        // Zero-init, with some useful defaults.
        static const COMMON_SETTINGS::AUTO_BACKUP s_defaultState = {
            .enabled = true,
            .format = BACKUP_FORMAT::INCREMENTAL,
            .location = BACKUP_LOCATION::PROJECT_DIR,
            .backup_on_autosave = false,
            .limit_total_files = 0,
            .limit_daily_files = 0,
            .min_interval = 0,
            .limit_total_size = COMMON_SETTINGS::AUTO_BACKUP::UNLIMITED_SIZE,
        };

        Pgm().GetCommonSettings()->m_Backup = s_defaultState;
    }

    SCOPED_SET_RESET<COMMON_SETTINGS::AUTO_BACKUP> m_backupReset;
};


// Load a project into the settings manager and unload it on destruction, keeping the global
// active-project state isolated even when a test aborts partway through.
struct SCOPED_PROJECT_LOAD
{
    SCOPED_PROJECT_LOAD( SETTINGS_MANAGER& aMgr, const wxString& aProjectFile ) :
            m_mgr( aMgr )
    {
        m_mgr.LoadProject( aProjectFile.ToStdString() );
    }

    ~SCOPED_PROJECT_LOAD() { m_mgr.UnloadProject( &m_mgr.Prj(), false ); }

    SETTINGS_MANAGER& m_mgr;
};


void writeTextFile( const wxString& aPath, const wxString& aContents )
{
    wxFFile f( aPath, wxT( "wb" ) );
    BOOST_REQUIRE( f.IsOpened() );
    f.Write( aContents );
    f.Close();
}


std::string readTextFile( const wxString& aPath )
{
    wxFFile f( aPath, wxT( "rb" ) );
    BOOST_REQUIRE( f.IsOpened() );

    wxString text;
    BOOST_REQUIRE( f.ReadAll( &text ) );

    return text.ToStdString();
}


std::string historyEntryBytes( const HISTORY_FILE_DATA& aEntry )
{
    // In the order the history reads them: the pieces, the content, the source file
    if( !aEntry.pieces.empty() )
    {
        std::string bytes;

        for( const HISTORY_PIECE& piece : aEntry.pieces )
            bytes += piece.Get();

        return bytes;
    }

    if( !aEntry.content.empty() )
        return aEntry.content;

    if( !aEntry.sourcePath.IsEmpty() )
        return readTextFile( aEntry.sourcePath );

    return std::string();
}


// One project seeded on disk and loaded, shared by the snapshot tests.
struct SNAPSHOT_PROJECT
{
    SNAPSHOT_PROJECT( const wxString& aDirPrefix, const wxString& aFileName ) :
            m_tempDir( aDirPrefix ),
            m_proPath( m_tempDir.ChildPathStr( aFileName ) )
    {
        writeTextFile( m_proPath, wxS( "{ \"meta\": { \"version\": 3 } }\n" ) );
        m_project = std::make_unique<SCOPED_PROJECT_LOAD>( m_mgr, m_proPath );
    }

    PROJECT&      Project() { return m_mgr.Prj(); }
    PROJECT_FILE& ProjectFile() { return m_mgr.Prj().GetProjectFile(); }

    SETTINGS_MANAGER                     m_mgr;
    KI_TEST::SCOPED_TEMP_DIR             m_tempDir;
    wxString                             m_proPath;
    std::unique_ptr<SCOPED_PROJECT_LOAD> m_project;
};


void addViaStackPreset( BOARD_DESIGN_SETTINGS& aSettings, const wxString& aName )
{
    VIA_STACK_PRESET preset;
    preset.m_Name = aName;
    aSettings.m_ViaStackPresets.push_back( preset );
}


// Snapshot the project and return the bytes recorded for the .kicad_pro.
std::string snapshotProjectBytes( PROJECT& aProject )
{
    std::vector<HISTORY_FILE_DATA> fileData;
    aProject.SaveToHistory( aProject.GetProjectPath(), fileData, true );

    auto it = std::find_if( fileData.begin(), fileData.end(),
                            []( const HISTORY_FILE_DATA& aEntry )
                            {
                                return aEntry.relativePath.EndsWith( wxS( ".kicad_pro" ) );
                            } );

    BOOST_REQUIRE( it != fileData.end() );

    return historyEntryBytes( *it );
}


// A project folder with a board on disk, and a history which takes what the test says the board holds
struct HISTORY_PROJECT
{
    // Written as the program writes it, since its notices show it: with the platform's separator throughout
    static wxString historyFolder( const wxString& aProjectPath )
    {
        wxFileName folder( aProjectPath, wxEmptyString );
        folder.AppendDir( wxS( ".history" ) );
        return folder.GetPath();
    }

    explicit HISTORY_PROJECT( const wxString& aPrefix ) :
            m_dir( aPrefix ),
            m_path( m_dir.PathStr() ),
            m_historyPath( historyFolder( m_path ) )
    {
        writeTextFile( m_path + wxS( "/p.kicad_pro" ), wxS( "{}\n" ) );
        writeTextFile( m_path + wxS( "/p.kicad_pcb" ), wxS( "(kicad_pcb)\n" ) );
    }

    void Register( LOCAL_HISTORY& aHistory )
    {
        aHistory.RegisterSaver( this,
                                [this]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                                {
                                    HISTORY_FILE_DATA entry;
                                    entry.relativePath = wxS( "p.kicad_pcb" );
                                    entry.content = m_board;
                                    aFileData.push_back( std::move( entry ) );
                                    return HISTORY_SAVER_RESULT::Produced;
                                } );
    }

    void Save( LOCAL_HISTORY& aHistory, const std::string& aBoard, const wxString& aTag = wxEmptyString )
    {
        m_board = aBoard;
        aHistory.RunRegisteredSaversAndCommit( m_path, wxS( "Test" ), aTag );
        aHistory.WaitForPendingSave();
    }

    KI_TEST::SCOPED_TEMP_DIR m_dir;
    wxString                 m_path;
    wxString                 m_historyPath;
    std::string              m_board;
};


using GIT_REPOSITORY_PTR = std::unique_ptr<git_repository, decltype( &git_repository_free )>;


GIT_REPOSITORY_PTR openHistory( const wxString& aHistoryPath )
{
    git_repository* repo = nullptr;
    BOOST_REQUIRE_EQUAL( git_repository_open( &repo, aHistoryPath.utf8_str() ), 0 );

    return GIT_REPOSITORY_PTR( repo, &git_repository_free );
}


// The paths of every file of the tree at HEAD, and how many commits lead to it
std::vector<std::string> headPaths( const wxString& aHistoryPath )
{
    GIT_REPOSITORY_PTR repo = openHistory( aHistoryPath );
    git_object*        tree = nullptr;
    BOOST_REQUIRE_EQUAL( git_revparse_single( &tree, repo.get(), "HEAD^{tree}" ), 0 );

    std::vector<std::string> paths;

    git_tree_walk(
            reinterpret_cast<git_tree*>( tree ), GIT_TREEWALK_PRE,
            []( const char* aRoot, const git_tree_entry* aEntry, void* aPaths )
            {
                if( git_tree_entry_type( aEntry ) == GIT_OBJECT_BLOB )
                {
                    static_cast<std::vector<std::string>*>( aPaths )->push_back( std::string( aRoot )
                                                                                 + git_tree_entry_name( aEntry ) );
                }

                return 0;
            },
            &paths );

    git_object_free( tree );
    return paths;
}


std::string headHash( const wxString& aHistoryPath )
{
    GIT_REPOSITORY_PTR repo = openHistory( aHistoryPath );
    git_oid            oid;

    if( git_reference_name_to_id( &oid, repo.get(), "HEAD" ) != 0 )
        return std::string();

    return git_oid_tostr_s( &oid );
}


// Takes away the branch HEAD points at, as an interrupted write can
void removeBranch( const wxString& aHistoryPath )
{
    GIT_REPOSITORY_PTR repo = openHistory( aHistoryPath );
    git_reference*     head = nullptr;
    BOOST_REQUIRE_EQUAL( git_repository_head( &head, repo.get() ), 0 );
    BOOST_REQUIRE_EQUAL( git_reference_delete( head ), 0 );
    git_reference_free( head );
}


// The notifications file is the user's, so it is put back afterwards
struct NOTIFICATIONS_RESTORE
{
    explicit NOTIFICATIONS_RESTORE( const wxString& aPath ) :
            m_path( aPath ),
            m_didExist( wxFileExists( aPath ) )
    {
        if( m_didExist )
            wxCopyFile( m_path, m_path + wxS( ".qa" ) );
    }

    ~NOTIFICATIONS_RESTORE()
    {
        if( m_didExist )
            wxRenameFile( m_path + wxS( ".qa" ), m_path, true );
        else if( wxFileExists( m_path ) )
            wxRemoveFile( m_path );
    }

    wxString m_path;
    bool     m_didExist;
};


// The text of the stored notification of this key once the pending report has run, or nothing
std::string noticeFor( const wxString& aStore, const wxString& aKey )
{
    wxAppConsole::GetInstance()->ProcessPendingEvents();

    if( !wxFileExists( aStore ) )
        return std::string();

    for( const nlohmann::json& entry : nlohmann::json::parse( readTextFile( aStore ) ) )
    {
        if( entry.at( "key" ) == std::string( aKey.utf8_str() ) )
            return entry.at( "description" ).get<std::string>();
    }

    return std::string();
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbHistoryAutosave )


/**
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/23737
 *
 * After importing a non-KiCad board, BOARD::SaveToHistory could be invoked from the autosave
 * timer while the board's project pointer was transiently null (between unloading the previous
 * project and linking the new one). The function then dereferenced GetProject() and crashed
 * with EXCEPTION_ACCESS_VIOLATION_READ. SaveToHistory must tolerate a null project and bail
 * out cleanly without crashing.
 */
BOOST_AUTO_TEST_CASE( SaveToHistoryWithNullProjectDoesNotCrash )
{
    BOARD                          board;
    std::vector<HISTORY_FILE_DATA> fileData;

    BOOST_REQUIRE( board.GetProject() == nullptr );

    BOOST_CHECK_NO_THROW( board.SaveToHistory( wxS( "/tmp/anywhere" ), fileData, true ) );
    BOOST_CHECK( fileData.empty() );
}


/**
 * SaveToHistory with a real project but no board filename should not produce any file data
 * (the board is unsaved). It must also not crash.
 */
BOOST_AUTO_TEST_CASE( SaveToHistoryUnsavedBoardProducesNothing )
{
    SETTINGS_MANAGER mgr;

    wxString tempDir = wxStandardPaths::Get().GetTempDir();
    wxString projectPath = tempDir + wxFileName::GetPathSeparator() + wxS( "pcb_autosave.kicad_pro" );

    mgr.LoadProject( projectPath.ToStdString() );

    BOARD board;
    board.SetProject( &mgr.Prj() );

    std::vector<HISTORY_FILE_DATA> fileData;

    BOOST_REQUIRE( board.GetFileName().IsEmpty() );
    BOOST_CHECK_NO_THROW( board.SaveToHistory( mgr.Prj().GetProjectPath(), fileData, true ) );
    BOOST_CHECK( fileData.empty() );

    // Detach project before BOARD destruction so design settings ownership unwinds cleanly
    board.ClearProject();
    mgr.UnloadProject( &mgr.Prj(), false );
}


/**
 * When pcbnew runs standalone with no project loaded, saving a board can land anywhere
 * on the filesystem. CommitFullProjectSnapshot used to recursively walk that directory
 * and call git_status_file on every entry. If the user saved into /tmp (or any directory
 * with millions of files), pcbnew would peg a CPU for hours. Verify that LOCAL_HISTORY
 * refuses to do any work for a directory that is not a real KiCad project.
 */
BOOST_AUTO_TEST_CASE( NoSnapshotWithoutProjectFile )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR notAProject( wxS( "kicad_qa_no_project" ) );
    const wxString&          path = notAProject.PathStr();

    // Drop a board file in but no .kicad_pro - this mirrors saving a board to /tmp
    // from standalone pcbnew.
    wxString boardPath = path + wxFileName::GetPathSeparator() + wxS( "stray.kicad_pcb" );
    writeTextFile( boardPath, wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;

    BOOST_CHECK( !history.Init( path ) );
    BOOST_CHECK( !history.CommitFullProjectSnapshot( path, wxS( "PCB Save" ) ) );
    BOOST_CHECK( !history.TagSave( path, wxS( "pcb" ) ) );

    // No .history directory should have been created.
    wxString historyDir = path + wxFileName::GetPathSeparator() + wxS( ".history" );
    BOOST_CHECK( !wxDirExists( historyDir ) );
}


/**
 * CommitFullProjectSnapshot collects files recursively. CommitSnapshot's legacy
 * path derives the project root from aFiles[0], so when the first file ends up
 * in a subdirectory the project root would be misidentified. CommitFullProjectSnapshot
 * must commit using the explicitly supplied project path regardless of what the
 * recursive walk happens to return first.
 */
BOOST_AUTO_TEST_CASE( CommitFullProjectSnapshotHandlesSubdirectories )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_subdirs" ) );
    const wxString&          path = project.PathStr();

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "subdirs.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "subdirs.kicad_pcb" ),
                   wxS( "(kicad_pcb (version 20240108))\n" ) );

    // Create a subdirectory whose contents will likely be collected before files at the
    // project root, exercising the subdirectory-first iteration order.
    wxString subDir = path + wxFileName::GetPathSeparator() + wxS( "libs" );
    BOOST_REQUIRE( wxFileName::Mkdir( subDir, 0777, wxPATH_MKDIR_FULL ) );
    writeTextFile( subDir + wxFileName::GetPathSeparator() + wxS( "fp.kicad_mod" ), wxS( "(footprint test)\n" ) );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( path, wxS( "Initial" ) ) );

    // History must have been created at the project root, not at the subdirectory.
    wxString historyDir = path + wxFileName::GetPathSeparator() + wxS( ".history" );
    BOOST_CHECK( wxDirExists( historyDir ) );
    BOOST_CHECK( !wxDirExists( subDir + wxFileName::GetPathSeparator() + wxS( ".history" ) ) );

    wxString headBefore = history.GetHeadHash( path );
    BOOST_REQUIRE( !headBefore.IsEmpty() );

    // Mutate a file in the subdirectory to ensure the next snapshot has work to do.
    writeTextFile( subDir + wxFileName::GetPathSeparator() + wxS( "fp.kicad_mod" ),
                   wxS( "(footprint test (modified))\n" ) );

    // CommitFullProjectSnapshot must commit using the project root, not derive a wrong
    // root from the first file in the recursive collection.
    BOOST_CHECK( history.CommitFullProjectSnapshot( path, wxS( "PCB Save" ) ) );

    wxString headAfter = history.GetHeadHash( path );
    BOOST_REQUIRE( !headAfter.IsEmpty() );
    BOOST_CHECK( headBefore != headAfter );
}


// Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24016
BOOST_AUTO_TEST_CASE( RestoreCommitPreservesZipBackupsDirectory )
{
    LIBGIT2_SCOPE libgit;

    // LOCAL_HISTORY early-exits when backups are disabled.
    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR tempProject( wxS( "kicad_qa_issue24016" ) );
    const wxString&          projectPath = tempProject.PathStr();

    wxString boardPath = projectPath + wxFileName::GetPathSeparator() + wxS( "issue24016.kicad_pcb" );
    writeTextFile( boardPath, wxS( "(kicad_pcb (version 20240108))\n" ) );

    // LOCAL_HISTORY refuses to operate on directories without a project file, so seed
    // the fixture with a minimal one to mirror a real KiCad project layout.
    wxString projectFile = projectPath + wxFileName::GetPathSeparator() + wxS( "issue24016.kicad_pro" );
    writeTextFile( projectFile, wxS( "{}\n" ) );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( projectPath, wxS( "Initial" ) ) );

    wxString headHash = history.GetHeadHash( projectPath );
    BOOST_REQUIRE( !headHash.IsEmpty() );

    // Mirror SETTINGS_MANAGER::BackupProject output: a sibling "<name>-backups" directory
    // containing one or more .zip archives.
    wxString backupsDir = projectPath + wxFileName::GetPathSeparator() + wxS( "issue24016-backups" );
    BOOST_REQUIRE( wxFileName::Mkdir( backupsDir, 0777, wxPATH_MKDIR_FULL ) );

    wxString zipPath = backupsDir + wxFileName::GetPathSeparator() + wxS( "issue24016-2026-04-22_120000.zip" );
    writeTextFile( zipPath, wxS( "pretend-zip-contents" ) );

    writeTextFile( boardPath, wxS( "(kicad_pcb (version 20240108) (dirty yes))\n" ) );

    BOOST_REQUIRE( history.RestoreCommit( projectPath, headHash, nullptr ) );

    BOOST_CHECK_MESSAGE( wxDirExists( backupsDir ), "zip backups directory must survive RestoreCommit" );
    BOOST_CHECK_MESSAGE( wxFileExists( zipPath ),
                         ".zip archive inside the backups directory must survive RestoreCommit" );
}


/**
 * Regression test: a user reported that opening a project containing a nested project and
 * accepting "restore previous version" deleted the entire nested project. The data-loss path
 * was that LOCAL_HISTORY treated the nested project's files as ordinary subtree contents,
 * captured them in the parent's snapshot, then on restore proposed them for deletion and
 * (because backupCurrentFiles renamed whole top-level entries) wiped the nested directory.
 *
 * The fix: collectProjectFiles() and findFilesToDelete() must skip subtrees that contain
 * their own .kicad_pro file, and the restore confirmation dialog must enter the
 * non-destructive "Keep All Files" path automatically when a nested project is at risk.
 *
 * This test exercises the simple reported scenario - nested project as a top-level subdir.
 */
BOOST_AUTO_TEST_CASE( RestoreCommitPreservesNestedProject )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR tempProject( wxS( "kicad_qa_nested_project" ) );
    const wxString&          projectPath = tempProject.PathStr();

    // Parent project (projectA): minimal .kicad_pro plus a board file.
    wxString parentPro = projectPath + wxFileName::GetPathSeparator() + wxS( "projectA.kicad_pro" );
    wxString parentPcb = projectPath + wxFileName::GetPathSeparator() + wxS( "projectA.kicad_pcb" );
    writeTextFile( parentPro, wxS( "{}\n" ) );
    writeTextFile( parentPcb, wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( projectPath, wxS( "Initial" ) ) );

    wxString headHash = history.GetHeadHash( projectPath );
    BOOST_REQUIRE( !headHash.IsEmpty() );

    // Now drop a nested project under projectA/. The user's scenario was that this nested
    // project was added AFTER the parent's snapshot was committed - so its files are not in
    // the restored commit, and a naive restore would propose them for deletion.
    wxString nestedDir = projectPath + wxFileName::GetPathSeparator() + wxS( "projectB" );
    BOOST_REQUIRE( wxFileName::Mkdir( nestedDir, 0777, wxPATH_MKDIR_FULL ) );

    wxString nestedPro = nestedDir + wxFileName::GetPathSeparator() + wxS( "projectB.kicad_pro" );
    wxString nestedPcb = nestedDir + wxFileName::GetPathSeparator() + wxS( "projectB.kicad_pcb" );
    wxString nestedSch = nestedDir + wxFileName::GetPathSeparator() + wxS( "projectB.kicad_sch" );
    writeTextFile( nestedPro, wxS( "{ \"nested\": true }\n" ) );
    writeTextFile( nestedPcb, wxS( "(kicad_pcb (version 20240108) (nested yes))\n" ) );
    writeTextFile( nestedSch, wxS( "(kicad_sch (version 20240108))\n" ) );

    // Modify the parent board so the restore actually has work to do.
    writeTextFile( parentPcb, wxS( "(kicad_pcb (version 20240108) (dirty yes))\n" ) );

    BOOST_REQUIRE( history.RestoreCommit( projectPath, headHash, nullptr ) );

    // The nested project's directory and every one of its files MUST survive the restore.
    BOOST_CHECK_MESSAGE( wxDirExists( nestedDir ), "nested project directory must survive RestoreCommit" );
    BOOST_CHECK_MESSAGE( wxFileExists( nestedPro ), "nested .kicad_pro must survive RestoreCommit" );
    BOOST_CHECK_MESSAGE( wxFileExists( nestedPcb ), "nested .kicad_pcb must survive RestoreCommit" );
    BOOST_CHECK_MESSAGE( wxFileExists( nestedSch ), "nested .kicad_sch must survive RestoreCommit" );

    // Parent project files were correctly restored.
    BOOST_CHECK( wxFileExists( parentPro ) );
    BOOST_CHECK( wxFileExists( parentPcb ) );
}


/**
 * The retained backup directory must be timestamped (Windows-safe, no colons) and survive
 * the success path of RestoreCommit so the user can recover any displaced file. Replaces
 * the old behavior where _restore_backup/ was unconditionally rmdir'd on success.
 */
BOOST_AUTO_TEST_CASE( RestoreCommitRetainsTimestampedBackup )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR tempProject( wxS( "kicad_qa_retained_backup" ) );
    const wxString&          projectPath = tempProject.PathStr();

    wxString boardPath = projectPath + wxFileName::GetPathSeparator() + wxS( "rb.kicad_pcb" );
    wxString projectFile = projectPath + wxFileName::GetPathSeparator() + wxS( "rb.kicad_pro" );
    writeTextFile( projectFile, wxS( "{}\n" ) );
    writeTextFile( boardPath, wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( projectPath, wxS( "Initial" ) ) );

    wxString headHash = history.GetHeadHash( projectPath );
    BOOST_REQUIRE( !headHash.IsEmpty() );

    // Mutate the board so restore has work to do (and produces a backup).
    writeTextFile( boardPath, wxS( "(kicad_pcb (version 20240108) (dirty yes))\n" ) );

    BOOST_REQUIRE( history.RestoreCommit( projectPath, headHash, nullptr ) );

    // Backups land at a SIBLING path (aProjectPath + "_restore_backup_<ts>"), so look in
    // the parent directory of the project. Same convention as the legacy "_restore_backup".
    wxString parentDir = wxFileName( projectPath ).GetPath();
    wxString leafPrefix = wxFileName( projectPath ).GetFullName() + wxS( "_restore_backup_" );

    wxDir dir( parentDir );
    BOOST_REQUIRE( dir.IsOpened() );

    wxString retainedBackup;
    bool     foundLegacyBackup = false;

    wxString name;
    for( bool cont = dir.GetFirst( &name, wxEmptyString, wxDIR_DIRS ); cont; cont = dir.GetNext( &name ) )
    {
        if( name.StartsWith( leafPrefix ) )
        {
            retainedBackup = parentDir + wxFileName::GetPathSeparator() + name;

            // No colons - Windows path-safe.
            BOOST_CHECK_MESSAGE( name.Find( ':' ) == wxNOT_FOUND, "retained backup directory name must not contain ':' "
                                                                  "(Windows-illegal in path components)" );
        }
        else if( name == wxFileName( projectPath ).GetFullName() + wxS( "_restore_backup" ) )
        {
            foundLegacyBackup = true;
        }
    }

    BOOST_CHECK_MESSAGE( !retainedBackup.IsEmpty(),
                         "RestoreCommit must retain a timestamped _restore_backup_<ts>/ sibling directory" );
    BOOST_CHECK_MESSAGE( !foundLegacyBackup,
                         "RestoreCommit must not leave the legacy non-timestamped _restore_backup/ behind" );

    // Clean up the retained backup so the test does not leak files into /tmp.
    if( !retainedBackup.IsEmpty() && wxDirExists( retainedBackup ) )
        wxFileName::Rmdir( retainedBackup, wxPATH_RMDIR_RECURSIVE );
}


/**
 * Snapshots must only commit KiCad managed files and user files in the project dir stay out.
 */
BOOST_AUTO_TEST_CASE( CommitFullProjectSnapshotExcludesNonKiCadFiles )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_privacy" ) );
    const wxString&          path = project.PathStr();

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" ),
                   wxS( "(kicad_pcb (version 20240108))\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_sch" ),
                   wxS( "(kicad_sch (version 20240108))\n" ) );

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "passwords.txt" ), wxS( "secret\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "datasheet.pdf" ), wxS( "fake pdf bytes\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "notes.md" ), wxS( "personal notes\n" ) );

    wxString subDir = path + wxFileName::GetPathSeparator() + wxS( "docs" );
    BOOST_REQUIRE( wxFileName::Mkdir( subDir, 0777, wxPATH_MKDIR_FULL ) );
    writeTextFile( subDir + wxFileName::GetPathSeparator() + wxS( "manual.txt" ), wxS( "irrelevant\n" ) );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( path, wxS( "Close" ) ) );

    wxString        hist = path + wxFileName::GetPathSeparator() + wxS( ".history" );
    git_repository* repo = nullptr;
    BOOST_REQUIRE_EQUAL( git_repository_open( &repo, hist.mb_str().data() ), 0 );

    git_oid head_oid;
    BOOST_REQUIRE_EQUAL( git_reference_name_to_id( &head_oid, repo, "HEAD" ), 0 );

    git_commit* head = nullptr;
    BOOST_REQUIRE_EQUAL( git_commit_lookup( &head, repo, &head_oid ), 0 );

    git_tree* tree = nullptr;
    BOOST_REQUIRE_EQUAL( git_commit_tree( &tree, head ), 0 );

    std::vector<std::string> committedPaths;
    git_tree_walk(
            tree, GIT_TREEWALK_PRE,
            []( const char* root, const git_tree_entry* entry, void* payload ) -> int
            {
                auto* paths = static_cast<std::vector<std::string>*>( payload );

                if( git_tree_entry_type( entry ) == GIT_OBJECT_BLOB )
                    paths->push_back( std::string( root ) + git_tree_entry_name( entry ) );

                return 0;
            },
            &committedPaths );

    git_tree_free( tree );
    git_commit_free( head );
    git_repository_free( repo );

    auto contains = [&]( const std::string& s )
    {
        return std::find( committedPaths.begin(), committedPaths.end(), s ) != committedPaths.end();
    };

    BOOST_CHECK_MESSAGE( contains( "p.kicad_pro" ), "kicad_pro must be committed" );
    BOOST_CHECK_MESSAGE( contains( "p.kicad_pcb" ), "kicad_pcb must be committed" );
    BOOST_CHECK_MESSAGE( contains( "p.kicad_sch" ), "kicad_sch must be committed" );

    BOOST_CHECK_MESSAGE( !contains( "passwords.txt" ), "passwords.txt must NOT appear in history" );
    BOOST_CHECK_MESSAGE( !contains( "datasheet.pdf" ), "datasheet.pdf must NOT appear in history" );
    BOOST_CHECK_MESSAGE( !contains( "notes.md" ), "notes.md must NOT appear in history" );
    BOOST_CHECK_MESSAGE( !contains( "docs/manual.txt" ), "subdirectory user content must NOT appear in history" );
}


/**
 * Idle autosave on a fresh project (saver output == disk) must not create an untagged
 * HEAD.  Real edits (saver output != disk) must commit.
 */
BOOST_AUTO_TEST_CASE( FirstAutosaveSkipsCommitWhenStagedMatchesDisk )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_first_idle_autosave" ) );
    const wxString&          path = project.PathStr();

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" ),
                   wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;

    // Mutating this between calls simulates the user editing the in-memory document.
    std::string inMemoryContent = "(kicad_pcb (version 20240108))\n";
    BOOST_REQUIRE_EQUAL( readTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" ) ),
                         inMemoryContent );

    auto saver = [&inMemoryContent]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
    {
        HISTORY_FILE_DATA entry;
        entry.relativePath = wxS( "p.kicad_pcb" );
        entry.content = inMemoryContent;
        aFileData.push_back( std::move( entry ) );
        return HISTORY_SAVER_RESULT::Produced;
    };

    history.RegisterSaver( &history, saver );

    // Saver output matches disk, must skip (autosave path: empty tagFileType).
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString ) );
    history.WaitForPendingSave();

    wxString histDir = path + wxFileName::GetPathSeparator() + wxS( ".history" );
    BOOST_CHECK( wxDirExists( histDir ) );

    wxString head = history.GetHeadHash( path );
    BOOST_CHECK_MESSAGE( head.IsEmpty(), "no untagged HEAD should exist after an idle first save" );

    // Real edit, must commit.
    inMemoryContent = "(kicad_pcb (version 20240108) (edited yes))\n";

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString ) );
    history.WaitForPendingSave();

    head = history.GetHeadHash( path );
    BOOST_CHECK_MESSAGE( !head.IsEmpty(), "in-memory edits diverging from disk must produce a commit" );

    history.UnregisterSaver( &history );
}


/**
 * A saver tied to a document's lifetime token must be skipped, and dropped, once the document is
 * destroyed.  The autosave timer is shared across editor frames, so a saver that outlives its
 * BOARD/SCHEMATIC would serialize freed memory -- the autosave-saver use-after-free behind the
 * crashes in EDA_BASE_FRAME::doAutoSave (Sentry KICAD-159V PCB, KICAD-17F5 SCH).
 */
BOOST_AUTO_TEST_CASE( SaverSkippedAfterOwningDocumentDestroyed )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_saver_lifetime" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    writeTextFile( path + sep + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + sep + wxS( "p.kicad_pcb" ), wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;

    // The saver only touches this heap counter, so it stays safe to invoke after the board is gone;
    // gating it on the board's token is the behaviour under test.
    auto                   runCount = std::make_shared<int>( 0 );
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();

    history.RegisterSaver(
            board.get(),
            [runCount]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
            {
                ++( *runCount );

                HISTORY_FILE_DATA entry;
                entry.relativePath = wxS( "p.kicad_pcb" );
                entry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
                aFileData.push_back( std::move( entry ) );
                return HISTORY_SAVER_RESULT::Produced;
            },
            board->GetHistoryLifetimeToken() );

    // Positive control: while the board is alive the saver runs.
    history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString );
    history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( *runCount, 1 );

    // Destroy the document; its expired token must make both runners skip and drop the saver.
    board.reset();

    history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString );
    history.WaitForPendingSave();
    BOOST_CHECK_MESSAGE( *runCount == 1, "commit runner invoked a saver whose board was destroyed" );

    history.RunRegisteredSaversAsAutosaveFiles( path );
    history.WaitForPendingSave();
    BOOST_CHECK_MESSAGE( *runCount == 1, "autosave-file runner invoked a saver whose board was destroyed" );
}


/**
 * Manual save on a fresh project (saver output == disk) must still commit, so the user's
 * first explicit save shows up in the history dialog.  Counterpart to
 * FirstAutosaveSkipsCommitWhenStagedMatchesDisk.
 */
BOOST_AUTO_TEST_CASE( FirstManualSaveAlwaysCommitsOnFreshProject )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_first_manual_save" ) );
    const wxString&          path = project.PathStr();

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" ),
                   wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;

    std::string inMemoryContent = "(kicad_pcb (version 20240108))\n";

    auto saver = [&inMemoryContent]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
    {
        HISTORY_FILE_DATA entry;
        entry.relativePath = wxS( "p.kicad_pcb" );
        entry.content = inMemoryContent;
        aFileData.push_back( std::move( entry ) );
        return HISTORY_SAVER_RESULT::Produced;
    };

    history.RegisterSaver( &history, saver );

    // Manual save (non-empty tagFileType) on fresh project: commit even when staged matches disk.
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Manual Save" ), wxS( "pcb" ) ) );

    wxString head = history.GetHeadHash( path );
    BOOST_CHECK_MESSAGE( !head.IsEmpty(), "manual save on a fresh project must commit even when staged matches disk" );

    history.UnregisterSaver( &history );
}


// With backups enabled but the format set to Zip, autosave uses legacy recovery files, so the
// incremental git-commit path must be a no-op rather than extending a history the user switched
// off (issue 24773).
BOOST_AUTO_TEST_CASE( ZipFormatSkipsIncrementalAutosave )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;
    Pgm().GetCommonSettings()->m_Backup.format = BACKUP_FORMAT::ZIP;
    Pgm().GetCommonSettings()->m_Backup.location = BACKUP_LOCATION::PROJECT_DIR;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_zip_skips_incremental" ) );
    const wxString&          path = project.PathStr();

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" ),
                   wxS( "(kicad_pcb (version 20240108))\n" ) );

    LOCAL_HISTORY history;

    auto saver = []( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
    {
        HISTORY_FILE_DATA entry;
        entry.relativePath = wxS( "p.kicad_pcb" );
        entry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
        aFileData.push_back( std::move( entry ) );
        return HISTORY_SAVER_RESULT::Produced;
    };

    history.RegisterSaver( &history, saver );

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString ) );
    history.WaitForPendingSave();

    BOOST_CHECK_MESSAGE( history.GetHeadHash( path ).IsEmpty(),
                         "zip backup format must not create incremental autosave commits" );

    history.UnregisterSaver( &history );
}


// The Zip backup format must reliably write legacy recovery files on autosave so a crash does
// not lose work between manual saves (issue 24773).
BOOST_AUTO_TEST_CASE( ZipFormatWritesRecoveryFiles )
{
    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;
    Pgm().GetCommonSettings()->m_Backup.format = BACKUP_FORMAT::ZIP;
    Pgm().GetCommonSettings()->m_Backup.location = BACKUP_LOCATION::PROJECT_DIR;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_zip_recovery_files" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    writeTextFile( path + sep + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );

    SETTINGS_MANAGER&   mgr = Pgm().GetSettingsManager();
    SCOPED_PROJECT_LOAD loadedProject( mgr, path + sep + wxS( "p.kicad_pro" ) );

    LOCAL_HISTORY history;

    auto saver = []( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
    {
        HISTORY_FILE_DATA entry;
        entry.relativePath = wxS( "p.kicad_pcb" );
        entry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
        aFileData.push_back( std::move( entry ) );
        return HISTORY_SAVER_RESULT::Produced;
    };

    history.RegisterSaver( &history, saver );

    BOOST_REQUIRE( history.RunRegisteredSaversAsAutosaveFiles( path ) );
    history.WaitForPendingSave();

    wxString autosavePath = path + sep + wxS( "_autosave-p.kicad_pcb" );
    BOOST_CHECK_MESSAGE( wxFileExists( autosavePath ), "zip backup format must write autosave recovery files" );

    history.UnregisterSaver( &history );
}


// A content-identical autosave with a newer mtime (cloud-sync touch) must not be flagged
// stale, or recovery prompts fire on every open with nothing to restore (issue 24126).
BOOST_AUTO_TEST_CASE( CloudSyncTouchedAutosaveFalselyFlaggedStale )
{
    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;
    Pgm().GetCommonSettings()->m_Backup.location = BACKUP_LOCATION::PROJECT_DIR;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_cloudsync_autosave" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    // FindStaleAutosaveFiles resolves the autosave root through the active project, so it must
    // be loaded; the .kicad_pro must exist on disk first for LoadProject to succeed.
    writeTextFile( path + sep + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );

    SETTINGS_MANAGER&   mgr = Pgm().GetSettingsManager();
    SCOPED_PROJECT_LOAD loadedProject( mgr, path + sep + wxS( "p.kicad_pro" ) );

    const wxString sourcePath = path + sep + wxS( "p.kicad_pcb" );
    const wxString autosavePath = path + sep + wxS( "_autosave-p.kicad_pcb" );
    const wxString boardContent = wxS( "(kicad_pcb (version 20240108))\n" );

    // Byte-identical source and "_autosave-" companion, mirroring a clean save.
    writeTextFile( sourcePath, boardContent );
    writeTextFile( autosavePath, boardContent );

    LOCAL_HISTORY history;

    // Cloud-sync touch gives the identical autosave a strictly newer mtime.
    wxDateTime srcMtime = wxFileName( sourcePath ).GetModificationTime();
    wxDateTime newerMtime = srcMtime + wxTimeSpan::Seconds( 60 );
    BOOST_REQUIRE( wxFileName( autosavePath ).SetTimes( &newerMtime, &newerMtime, nullptr ) );

    std::vector<wxString> exts{ wxS( "kicad_pcb" ) };
    auto                  stale = history.FindStaleAutosaveFiles( path, exts );

    BOOST_CHECK_MESSAGE( stale.empty(), "Content-identical autosave with newer mtime was flagged stale, "
                                        "triggering a spurious recovery prompt (issue 24126)" );
}


// Counterpart to the above: an autosave whose content genuinely differs (a real unsaved edit)
// must still be flagged stale so recovery continues to fire.
BOOST_AUTO_TEST_CASE( DivergentAutosaveStillFlaggedStale )
{
    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;
    Pgm().GetCommonSettings()->m_Backup.location = BACKUP_LOCATION::PROJECT_DIR;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_divergent_autosave" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    writeTextFile( path + sep + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );

    SETTINGS_MANAGER&   mgr = Pgm().GetSettingsManager();
    SCOPED_PROJECT_LOAD loadedProject( mgr, path + sep + wxS( "p.kicad_pro" ) );

    const wxString sourcePath = path + sep + wxS( "p.kicad_pcb" );
    const wxString autosavePath = path + sep + wxS( "_autosave-p.kicad_pcb" );

    // Autosave content diverges from the source, a genuine unsaved edit to recover.
    writeTextFile( sourcePath, wxS( "(kicad_pcb (version 20240108))\n" ) );
    writeTextFile( autosavePath, wxS( "(kicad_pcb (version 20240108) (edited yes))\n" ) );

    LOCAL_HISTORY history;

    wxDateTime srcMtime = wxFileName( sourcePath ).GetModificationTime();
    wxDateTime newerMtime = srcMtime + wxTimeSpan::Seconds( 60 );
    BOOST_REQUIRE( wxFileName( autosavePath ).SetTimes( &newerMtime, &newerMtime, nullptr ) );

    std::vector<wxString> exts{ wxS( "kicad_pcb" ) };
    auto                  stale = history.FindStaleAutosaveFiles( path, exts );

    BOOST_CHECK_MESSAGE( stale.size() == 1, "Genuinely divergent autosave must still be flagged stale for recovery" );
}


// Revert discards the edits an autosave holds, so a reload must not offer it for recovery (WIN-49).
BOOST_AUTO_TEST_CASE( RevertDiscardsTheReloadedDocumentsAutosave )
{
    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;
    Pgm().GetCommonSettings()->m_Backup.location = BACKUP_LOCATION::PROJECT_DIR;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_revert_autosave" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    writeTextFile( path + sep + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );

    SETTINGS_MANAGER&   mgr = Pgm().GetSettingsManager();
    SCOPED_PROJECT_LOAD loadedProject( mgr, path + sep + wxS( "p.kicad_pro" ) );

    const wxString sourcePath = path + sep + wxS( "p.kicad_pcb" );
    const wxString autosavePath = path + sep + wxS( "_autosave-p.kicad_pcb" );
    const wxString schAutosave = path + sep + wxS( "_autosave-p.kicad_sch" );
    const wxString board =
            wxString::FromUTF8( readTextFile( KI_TEST::GetPcbnewTestDataDir() + "api_kitchen_sink.kicad_pcb" ) );

    writeTextFile( sourcePath, board );
    writeTextFile( autosavePath, board + wxS( "\n" ) );
    writeTextFile( path + sep + wxS( "p.kicad_sch" ), wxS( "(kicad_sch)\n" ) );
    writeTextFile( schAutosave, wxS( "(kicad_sch (edited yes))\n" ) );

    wxDateTime newerMtime = wxFileName( sourcePath ).GetModificationTime() + wxTimeSpan::Seconds( 60 );
    BOOST_REQUIRE( wxFileName( autosavePath ).SetTimes( &newerMtime, &newerMtime, nullptr ) );
    BOOST_REQUIRE( wxFileName( schAutosave ).SetTimes( &newerMtime, &newerMtime, nullptr ) );

    LOCAL_HISTORY         history;
    std::vector<wxString> exts{ wxS( "kicad_pcb" ) };

    auto offered = history.ResolveAutosavesForLoad( path, exts, false );
    BOOST_CHECK_EQUAL( offered.size(), 1u );
    BOOST_REQUIRE( wxFileExists( autosavePath ) );

    offered = history.ResolveAutosavesForLoad( path, exts, true );
    BOOST_CHECK( offered.empty() );
    BOOST_CHECK( !wxFileExists( autosavePath ) );
    BOOST_CHECK_MESSAGE( wxFileExists( schAutosave ), "revert of a board must not drop the schematic autosave" );
}


BOOST_AUTO_TEST_CASE( EnforceSizeLimitKeepsUnstagedFilesInNextSnapshot )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_trim_partial_save" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    writeTextFile( path + sep + wxS( "trim.kicad_pro" ), wxS( "{}\n" ) );
    writeTextFile( path + sep + wxS( "trim.kicad_pcb" ), wxS( "(kicad_pcb (version 20240108))\n" ) );
    writeTextFile( path + sep + wxS( "trim.kicad_sch" ), wxS( "(kicad_sch (version 20240108))\n" ) );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( path, wxS( "Initial" ) ) );

    writeTextFile( path + sep + wxS( "trim.kicad_pcb" ), wxS( "(kicad_pcb (version 20240108) (net 1))\n" ) );
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( path, wxS( "Second" ) ) );

    BOOST_REQUIRE( history.EnforceSizeLimit( path, 1 ) );

    writeTextFile( path + sep + wxS( "trim.kicad_sch" ), wxS( "(kicad_sch (version 20240108) (mod))\n" ) );
    BOOST_REQUIRE( history.CommitSnapshot( { path + sep + wxS( "trim.kicad_sch" ) }, wxS( "Sch Save" ) ) );

    wxString        historyDir = path + sep + wxS( ".history" );
    git_repository* repo = nullptr;
    BOOST_REQUIRE( git_repository_open( &repo, historyDir.mb_str().data() ) == 0 );

    git_oid     headOid;
    git_commit* head = nullptr;
    git_tree*   tree = nullptr;
    BOOST_REQUIRE( git_reference_name_to_id( &headOid, repo, "HEAD" ) == 0 );
    BOOST_REQUIRE( git_commit_lookup( &head, repo, &headOid ) == 0 );
    BOOST_REQUIRE( git_commit_tree( &tree, head ) == 0 );

    BOOST_CHECK_MESSAGE( git_tree_entry_byname( tree, "trim.kicad_sch" ),
                         "schematic missing from snapshot after trim" );
    BOOST_CHECK_MESSAGE( git_tree_entry_byname( tree, "trim.kicad_pcb" ), "board dropped from snapshot after trim" );
    BOOST_CHECK_MESSAGE( git_tree_entry_byname( tree, "trim.kicad_pro" ),
                         "project file dropped from snapshot after trim" );

    git_tree_free( tree );
    git_commit_free( head );
    git_repository_free( repo );
}


// A snapshot must serialize the live project settings, not copy the stale file from disk.
BOOST_AUTO_TEST_CASE( ProjectSnapshotCarriesUnsavedSettings )
{
    SNAPSHOT_PROJECT tc( wxS( "kicad_qa_pro_snapshot" ), wxS( "snap.kicad_pro" ) );
    BOOST_REQUIRE( tc.m_mgr.SaveProject() );

    BOARD_DESIGN_SETTINGS bds( &tc.ProjectFile(), "board.design_settings" );
    addViaStackPreset( bds, wxS( "History Preset" ) );

    std::string bytes = snapshotProjectBytes( tc.Project() );

    BOOST_CHECK_MESSAGE( bytes.find( "History Preset" ) != std::string::npos,
                         "project file snapshot must carry the unsaved via stack preset" );
}


// Excluding a DRC marker, commenting on it and un-excluding it each reach the next snapshot, with no DRC run or save
// in between (#659)
BOOST_AUTO_TEST_CASE( ProjectSnapshotFollowsDRCExclusions )
{
    SNAPSHOT_PROJECT tc( wxS( "kicad_qa_exclusion_snapshot" ), wxS( "exclusion.kicad_pro" ) );
    BOARD            board;
    board.SetProject( &tc.Project() );

    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
    item->SetItems( KIID(), KIID() );
    const std::string itemId = item->GetMainItemID().AsStdString();

    PCB_MARKER* marker = new PCB_MARKER( item, VECTOR2I( 1000, 1000 ), F_Cu );
    board.Add( marker );

    auto isInSnapshot = [&]( const std::string& aText )
    {
        return snapshotProjectBytes( tc.Project() ).find( aText ) != std::string::npos;
    };

    BOOST_CHECK( !isInSnapshot( itemId ) );

    board.SetMarkerExcluded( marker, true, wxS( "first reason" ) );
    BOOST_CHECK( marker->IsExcluded() );
    BOOST_CHECK( isInSnapshot( itemId ) );
    BOOST_CHECK( isInSnapshot( "first reason" ) );

    board.SetMarkerExcluded( marker, true, wxS( "second reason" ) );
    BOOST_CHECK( isInSnapshot( itemId ) );
    BOOST_CHECK( isInSnapshot( "second reason" ) );
    BOOST_CHECK( !isInSnapshot( "first reason" ) );

    board.SetMarkerExcluded( marker, false );
    BOOST_CHECK( !marker->IsExcluded() );
    BOOST_CHECK( !isInSnapshot( itemId ) );

    board.ClearProject();
}


// What Exclude Marker, Remove Exclusion and the violation detail box do to the board: the exclusion is in the saved
// project, a board that loads it has the violation excluded, and removing it there takes it out again (#1008)
BOOST_AUTO_TEST_CASE( ChangedExclusionsSurviveASaveAndReload )
{
    SNAPSHOT_PROJECT tc( wxS( "kicad_qa_exclusion_reload" ), wxS( "reload.kicad_pro" ) );

    // The violating objects, with the same ids on the board that is loaded later
    const KIID firstId;
    const KIID secondId;

    auto addTracks = [&]( BOARD& aBoard ) -> PCB_TRACK*
    {
        PCB_TRACK* first = new PCB_TRACK( &aBoard );
        PCB_TRACK* second = new PCB_TRACK( &aBoard );
        const_cast<KIID&>( first->m_Uuid ) = firstId;
        const_cast<KIID&>( second->m_Uuid ) = secondId;
        aBoard.Add( first );
        aBoard.Add( second );
        return first;
    };

    std::string saved;

    {
        BOARD board;
        board.SetProject( &tc.Project() );
        PCB_TRACK* track = addTracks( board );

        std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
        item->SetItems( firstId, secondId );
        PCB_MARKER* marker = new PCB_MARKER( item, VECTOR2I( 1000, 1000 ), F_Cu );
        board.Add( marker );

        std::shared_ptr<DRC_ITEM> otherItem = DRC_ITEM::Create( DRCE_CLEARANCE );
        otherItem->SetItems( firstId );
        PCB_MARKER* otherMarker = new PCB_MARKER( otherItem, VECTOR2I( 2000, 2000 ), F_Cu );
        board.Add( otherMarker );

        BOOST_CHECK_EQUAL( DRC_TOOL::ChangeExclusions( board, { marker }, true ).size(), 1u );
        BOOST_CHECK( marker->IsExcluded() );
        BOOST_CHECK( !otherMarker->IsExcluded() );

        // An exclusion that is there keeps its comment
        board.SetMarkerExcluded( marker, true, wxS( "the reason" ) );
        BOOST_CHECK( DRC_TOOL::ChangeExclusions( board, { marker }, true ).empty() );
        BOOST_CHECK_EQUAL( marker->GetComment(), wxString( wxS( "the reason" ) ) );

        // The object's menu lists the violation that is shown first, then the excluded one
        PCB_SELECTION onTrack;
        onTrack.Add( track );
        const std::vector<PCB_MARKER*> listed = DRC_TOOL::ViolationsOf( board, onTrack );
        BOOST_REQUIRE_EQUAL( listed.size(), 2u );
        BOOST_CHECK( listed[0] == otherMarker );
        BOOST_CHECK( listed[1] == marker );

        BOOST_REQUIRE( tc.m_mgr.SaveProject() );
        saved = readTextFile( tc.m_proPath );
        board.ClearProject();
    }

    BOOST_CHECK( saved.find( firstId.AsStdString() ) != std::string::npos );
    BOOST_CHECK( saved.find( "the reason" ) != std::string::npos );

    // Closed here, so that the project opened again is not locked
    tc.m_project.reset();

    {
        SETTINGS_MANAGER manager;
        BOOST_REQUIRE( manager.LoadProject( tc.m_proPath ) );

        BOARD board;
        addTracks( board );
        board.SetProject( &manager.Prj() );

        for( PCB_MARKER* marker : board.ResolveDRCExclusions( true ) )
            board.Add( marker );

        BOOST_REQUIRE_EQUAL( board.Markers().size(), 1u );
        PCB_MARKER* marker = board.Markers().front();
        BOOST_CHECK( marker->IsExcluded() );
        BOOST_CHECK_EQUAL( marker->GetComment(), wxString( wxS( "the reason" ) ) );

        BOOST_CHECK_EQUAL( DRC_TOOL::ChangeExclusions( board, { marker }, false ).size(), 1u );
        BOOST_CHECK( !marker->IsExcluded() );
        BOOST_REQUIRE( manager.SaveProject() );
        board.ClearProject();
    }

    BOOST_CHECK( readTextFile( tc.m_proPath ).find( firstId.AsStdString() ) == std::string::npos );
}


// The snapshot flush must not swallow the next real save.
BOOST_AUTO_TEST_CASE( ProjectSaveStillWritesAfterSnapshot )
{
    SNAPSHOT_PROJECT tc( wxS( "kicad_qa_pro_snapshot_save" ), wxS( "snapsave.kicad_pro" ) );
    BOOST_REQUIRE( tc.m_mgr.SaveProject() );

    PROJECT_FILE&         projectFile = tc.ProjectFile();
    BOARD_DESIGN_SETTINGS bds( &projectFile, "board.design_settings" );
    addViaStackPreset( bds, wxS( "History Preset" ) );

    projectFile.m_TextVars[wxS( "HISTORY_VAR" )] = wxS( "kept" );

    snapshotProjectBytes( tc.Project() );

    BOOST_CHECK_MESSAGE( projectFile.SaveToFile( tc.m_tempDir.PathStr() ),
                         "a real save after the snapshot must still write the file" );

    std::string onDisk = readTextFile( tc.m_proPath );

    BOOST_CHECK_MESSAGE( onDisk.find( "History Preset" ) != std::string::npos,
                         "the via stack preset must reach the file after the snapshot" );
    BOOST_CHECK_MESSAGE( onDisk.find( "HISTORY_VAR" ) != std::string::npos,
                         "the text variable must reach the file after the snapshot" );
}


// A snapshot of a clean project must not make the next save rewrite an unchanged file (#24402).
BOOST_AUTO_TEST_CASE( ProjectSnapshotDoesNotDirtyACleanProject )
{
    SNAPSHOT_PROJECT tc( wxS( "kicad_qa_pro_snapshot_clean" ), wxS( "snapclean.kicad_pro" ) );

    PROJECT_FILE&         projectFile = tc.ProjectFile();
    BOARD_DESIGN_SETTINGS bds( &projectFile, "board.design_settings" );

    BOOST_REQUIRE( tc.m_mgr.SaveProject() );

    std::string before = readTextFile( tc.m_proPath );

    snapshotProjectBytes( tc.Project() );

    BOOST_CHECK_MESSAGE( !projectFile.SaveToFile( tc.m_tempDir.PathStr() ),
                         "an unchanged project must not be rewritten after a snapshot" );
    BOOST_CHECK_EQUAL( before, readTextFile( tc.m_proPath ) );
}


// History compares read the rules and library tables from the snapshot, so it must track them
BOOST_AUTO_TEST_CASE( ProjectSnapshotTracksRulesAndLibTables )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    SNAPSHOT_PROJECT tc( wxS( "kicad_qa_pro_snapshot_files" ), wxS( "files.kicad_pro" ) );
    const wxString   rules = tc.m_tempDir.ChildPathStr( wxS( "files.kicad_dru" ) );
    const wxString   path = tc.Project().GetProjectPath();

    writeTextFile( rules, wxS( "(version 1)\n" ) );
    writeTextFile( tc.m_tempDir.ChildPathStr( wxS( "fp-lib-table" ) ), wxS( "(fp_lib_table)\n" ) );

    LOCAL_HISTORY history;
    history.RegisterProjectSaver( &tc.Project() );

    auto headHas = [&]( const char* aName )
    {
        git_repository* repo = nullptr;
        BOOST_REQUIRE( git_repository_open( &repo, ( path + wxS( ".history" ) ).mb_str().data() ) == 0 );

        git_oid     headOid;
        git_commit* head = nullptr;
        git_tree*   tree = nullptr;
        BOOST_REQUIRE( git_reference_name_to_id( &headOid, repo, "HEAD" ) == 0 );
        BOOST_REQUIRE( git_commit_lookup( &head, repo, &headOid ) == 0 );
        BOOST_REQUIRE( git_commit_tree( &tree, head ) == 0 );

        const bool found = git_tree_entry_byname( tree, aName ) != nullptr;

        git_tree_free( tree );
        git_commit_free( head );
        git_repository_free( repo );
        return found;
    };

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Save" ), wxS( "pcb" ) ) );
    BOOST_CHECK( headHas( "files.kicad_dru" ) );
    BOOST_CHECK( headHas( "fp-lib-table" ) );

    BOOST_REQUIRE( wxRemoveFile( rules ) );
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Save" ), wxS( "pcb" ) ) );
    BOOST_CHECK( !headHas( "files.kicad_dru" ) );

    history.UnregisterSaver( &tc.Project() );
}


// The blob id of the board file in the history's HEAD under a project, or empty when there is none
static std::string headBoardBlobId( const wxString& aProjectPath, const char* aRelativePath )
{
    wxString        historyPath = aProjectPath + wxFileName::GetPathSeparator() + wxS( ".history" );
    git_repository* repo = nullptr;

    if( git_repository_open( &repo, historyPath.utf8_str() ) != 0 )
        return std::string();

    std::string id;
    git_object* object = nullptr;

    if( git_revparse_single( &object, repo, ( std::string( "HEAD:" ) + aRelativePath ).c_str() ) == 0 )
    {
        id = git_oid_tostr_s( git_object_id( object ) );
        git_object_free( object );
    }

    git_repository_free( repo );
    return id;
}


static std::string readBytes( const wxString& aPath )
{
    wxFFile file( aPath, wxT( "rb" ) );
    BOOST_REQUIRE( file.IsOpened() );

    std::string bytes( static_cast<size_t>( file.Length() ), '\0' );
    BOOST_REQUIRE_EQUAL( file.Read( bytes.data(), bytes.size() ), bytes.size() );
    return bytes;
}


static std::string blobId( const std::string& aBytes )
{
    git_oid oid;
    BOOST_REQUIRE_EQUAL( git_odb_hash( &oid, aBytes.data(), aBytes.size(), GIT_OBJECT_BLOB ), 0 );
    return git_oid_tostr_s( &oid );
}


/**
 * The PCB editor hands the history a snapshot of the board's kept text as one piece, joined by the pool thread.  The
 * commit must hold, byte for byte, the file an explicit save writes at that moment, while the board goes on changing
 * and further snapshots share the first one's pieces (a refilled zone's fills).  A hand-over dropped by a cycle that
 * another saver found not ready is never stored, so the saver, which follows the editor's rule, offers the board again
 * and the next cycle commits it; once stored, the unchanged board is not handed over again.
 */
BOOST_AUTO_TEST_CASE( AKeptSnapshotCommitsTheSavedFileWhileTheBoardChanges )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_PGM_BACKUP_SETTINGS restorePgmBackup;

    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;
    KI_TEST::LoadBoard( settingsManager, wxS( "../../../demos/video/video" ), board );
    BOOST_REQUIRE( board && !board->Zones().empty() );

    TOOL_MANAGER toolManager;
    toolManager.SetEnvironment( board.get(), nullptr, nullptr, nullptr, nullptr );

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_history_kept_snapshot" ) );
    const wxString&          path = project.PathStr();
    const wxString           boardPath = path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" );

    writeTextFile( path + wxFileName::GetPathSeparator() + wxS( "p.kicad_pro" ), wxS( "{}\n" ) );

    BOARD_HISTORY_TEXT text( *board );
    text.Start();
    text.CatchUpFully();

    std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> snapshot = text.TakeSnapshot();
    BOOST_REQUIRE( snapshot );
    BOOST_REQUIRE( snapshot->DeferredCount() > 0 );

    // What an explicit save writes at the moment of the snapshot
    PCB_IO_KICAD_SEXPR().SaveBoard( boardPath, *board );
    const std::string saved = readBytes( boardPath );

    // Kept as bytes only: a history with no commit yet skips a first commit that matches the files on disk
    BOOST_REQUIRE( wxRemoveFile( boardPath ) );

    // The board saver's rule: nothing to save only when unchanged since a hand-over the history stored
    HISTORY_HAND_OVER handOver;
    int               handedOver = 0;
    bool              isOtherReady = false;

    // The history asks its savers in the order of their keys, and a not-ready answer ends the cycle: the board saver
    // is keyed first, so the cycle is dropped after it ran
    const char saverKeys[2] = {};

    LOCAL_HISTORY history;
    history.RegisterSaver( &saverKeys[0],
                           [&]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               if( handOver.IsStored( snapshot->m_changeCount ) )
                                   return HISTORY_SAVER_RESULT::NothingToSave;

                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.pieces.push_back( BOARD_HISTORY_TEXT::MakeHistoryPiece( *snapshot ) );
                               entry.prettify = true;
                               handOver.Record( entry, snapshot->m_changeCount );
                               aFileData.push_back( std::move( entry ) );
                               ++handedOver;
                               return HISTORY_SAVER_RESULT::Produced;
                           } );
    history.RegisterSaver( &saverKeys[1],
                           [&]( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool )
                           {
                               return isOtherReady ? HISTORY_SAVER_RESULT::NothingToSave
                                                   : HISTORY_SAVER_RESULT::NotReady;
                           } );

    bool isNotReady = false;
    BOOST_CHECK( !history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();
    BOOST_CHECK( isNotReady );
    BOOST_CHECK_EQUAL( handedOver, 1 );
    BOOST_CHECK( !handOver.IsStored( snapshot->m_changeCount ) );
    BOOST_CHECK( headBoardBlobId( path, "p.kicad_pcb" ).empty() );

    // The dropped hand-over is offered again

    isOtherReady = true;
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    BOOST_CHECK( !isNotReady );

    // The board changes, and is snapshotted again, while the pool thread joins the first snapshot
    std::vector<ZONE*> zones( board->Zones().begin(), board->Zones().end() );

    for( int round = 1; round <= 3; ++round )
    {
        BOARD_COMMIT commit( &toolManager, true, false );
        commit.Modify( zones[0] );
        zones[0]->SetZoneName( wxString::Format( wxS( "round %d" ), round ) );
        commit.Push( wxT( "Edit" ), SKIP_UNDO | SKIP_TEARDROPS );
        text.OnBoardModified();

        BOARD_COMMIT       fillCommit( &toolManager, true, false );
        ZONE_FILLER        filler( board.get(), &fillCommit );
        std::vector<ZONE*> one = { zones[0] };
        BOOST_CHECK( filler.Fill( one ) );
        fillCommit.Push( wxT( "Fill" ), SKIP_UNDO | SKIP_TEARDROPS | ZONE_FILL_OP | SKIP_CONNECTIVITY );
        text.OnBoardModified();

        text.CatchUpFully();
        std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> later = text.TakeSnapshot();
        BOOST_REQUIRE( later );
        BOOST_CHECK( later->Join() != snapshot->Join() );
    }

    history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( handedOver, 2 );
    BOOST_CHECK( handOver.IsStored( snapshot->m_changeCount ) );
    BOOST_CHECK_EQUAL( headBoardBlobId( path, "p.kicad_pcb" ), blobId( saved ) );

    // Stored, the same board is not handed over again
    BOOST_CHECK( !history.RunRegisteredSaversAndCommit( path, wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( handedOver, 2 );

    history.UnregisterSaver( &saverKeys[0] );
    history.UnregisterSaver( &saverKeys[1] );
}


/// Reaches the parameters and nested settings that a JSON_SETTINGS keeps to itself
struct SETTINGS_ACCESS : public JSON_SETTINGS
{
    static const std::vector<PARAM_BASE*>& Params( const JSON_SETTINGS& aSettings )
    {
        return aSettings.*( &SETTINGS_ACCESS::m_params );
    }

    static const std::vector<NESTED_SETTINGS*>& Nested( const JSON_SETTINGS& aSettings )
    {
        return aSettings.*( &SETTINGS_ACCESS::m_nested_settings );
    }
};


/**
 * The history compares and stores each of the project's settings in one step (#620).  On a large project's file, every
 * parameter must report and store what the two steps did.  What it stores is compared as text, as the file would hold
 * it.
 */
BOOST_AUTO_TEST_CASE( EveryProjectSettingIsStoredInOneStepAsInTwo )
{
    const std::filesystem::path source = std::filesystem::path( KI_TEST::GetPcbnewTestDataDir() ) / ".." / ".." / ".."
                                         / "demos" / "jetson-agx-thor-baseboard"
                                         / "jetson-agx-thor-baseboard.kicad_pro";

    KI_TEST::SCOPED_TEMP_DIR tempDir( wxS( "kicad_qa_history_one_step" ) );
    const wxString           projectPath = tempDir.ChildPathStr( wxS( "p.kicad_pro" ) );

    writeTextFile( projectPath, readTextFile( wxString::FromUTF8( source.string() ) ) );

    SETTINGS_MANAGER    settingsManager;
    SCOPED_PROJECT_LOAD project( settingsManager, projectPath );
    BOARD               board;
    board.SetProject( &settingsManager.Prj() );

    PROJECT_FILE& projectFile = settingsManager.Prj().GetProjectFile();
    int           compared = 0;
    int           changed = 0;

    std::function<void( JSON_SETTINGS& )> compareAll = [&]( JSON_SETTINGS& aSettings )
    {
        for( NESTED_SETTINGS* nested : SETTINGS_ACCESS::Nested( aSettings ) )
            compareAll( *nested );

        for( const PARAM_BASE* param : SETTINGS_ACCESS::Params( aSettings ) )
        {
            const std::string&                  path = param->GetJsonPath();
            const std::optional<nlohmann::json> before = aSettings.GetJson( path );

            const bool matchesFile = param->MatchesFile( aSettings );
            param->Store( &aSettings );
            const std::optional<nlohmann::json> inTwoSteps = aSettings.GetJson( path );

            // A key the file did not have cannot be taken out again, so only its stored value is compared
            if( before )
                aSettings.Set<nlohmann::json>( path, *before );

            const bool                          matched = param->StoreAndCompare( &aSettings );
            const std::optional<nlohmann::json> inOneStep = aSettings.GetJson( path );

            BOOST_TEST_CONTEXT( aSettings.GetFilename() << " " << path )
            {
                if( before )
                    BOOST_CHECK_EQUAL( matched, matchesFile );

                BOOST_REQUIRE_EQUAL( inOneStep.has_value(), inTwoSteps.has_value() );

                if( inOneStep )
                    BOOST_CHECK_EQUAL( inOneStep->dump(), inTwoSteps->dump() );
            }

            compared++;
            changed += matchesFile ? 0 : 1;
        }
    };

    compareAll( projectFile );
    BOOST_CHECK_GT( compared, 100 );

    // Again with settings that differ from the store: a net class and the board's rules
    projectFile.NetSettings()->GetDefaultNetclass()->SetClearance( 123456 );
    board.GetDesignSettings().m_MinClearance += 1000;
    addViaStackPreset( board.GetDesignSettings(), wxS( "one step" ) );

    changed = 0;
    compareAll( projectFile );
    BOOST_CHECK_GE( changed, 3 );

    board.ClearProject();
}

// A history which cannot be written was only traced, so the user went on believing there were backups (#1179)
BOOST_AUTO_TEST_CASE( UnusableHistoryIsSaidOnceUntilABackupSucceeds )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    SNAPSHOT_PROJECT           project( wxS( "kicad_qa_history_report" ), wxS( "report.kicad_pro" ) );

    const wxString projectPath = project.Project().GetProjectPath();
    const wxString key = wxS( "local-history:" ) + projectPath;
    const wxString store = wxFileName( PATHS::GetUserCachePath(), wxS( "notifications.json" ) ).GetFullPath();

    NOTIFICATIONS_RESTORE restoreStore( store );

    auto isReported = [&]()
    {
        return !noticeFor( store, key ).empty();
    };

    LOCAL_HISTORY history;
    history.RegisterProjectSaver( &project.Project() );

    // A file where the history's folder belongs
    const wxString historyDir = projectPath + wxS( ".history" );
    writeTextFile( historyDir, wxS( "not a folder\n" ) );

    history.RunRegisteredSaversAndCommit( projectPath, wxS( "PCB Save" ), wxS( "pcb" ) );
    BOOST_CHECK( isReported() );

    // A lasting fault stays dismissed
    Pgm().GetNotificationsManager().Remove( key );
    history.RunRegisteredSaversAndCommit( projectPath, wxS( "PCB Save" ), wxS( "pcb" ) );
    BOOST_CHECK( !isReported() );

    // A backup which works withdraws the notification, and the next fault is said again
    BOOST_REQUIRE( wxRemoveFile( historyDir ) );
    history.RunRegisteredSaversAndCommit( projectPath, wxS( "PCB Save" ), wxS( "pcb" ) );
    BOOST_CHECK( !isReported() );

    BOOST_REQUIRE( wxFileName::Rmdir( historyDir, wxPATH_RMDIR_RECURSIVE ) );
    writeTextFile( historyDir, wxS( "not a folder\n" ) );
    history.RunRegisteredSaversAndCommit( projectPath, wxS( "PCB Save" ), wxS( "pcb" ) );
    BOOST_CHECK( isReported() );

    Pgm().GetNotificationsManager().Remove( key );
    BOOST_REQUIRE( wxRemoveFile( historyDir ) );
}


BOOST_AUTO_TEST_CASE( FailedCommitStaysOutOfTheIndex )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_history_index" ) );
    LOCAL_HISTORY              history;

    project.Register( history );
    project.Save( history, "(kicad_pcb first)\n", wxS( "pcb" ) );

    const std::string indexPath = ( project.m_historyPath + wxS( "/.git/index" ) ).ToStdString();
    const std::string before = readTextFile( indexPath );

    git_reference* head = nullptr;
    std::string    branch;
    {
        GIT_REPOSITORY_PTR repo = openHistory( project.m_historyPath );
        BOOST_REQUIRE_EQUAL( git_repository_head( &head, repo.get() ), 0 );
        branch = git_reference_name( head );
        git_reference_free( head );
    }

    // A lock on the branch makes the commit fail after the file is staged
    const wxString lock = project.m_historyPath + wxS( "/.git/" ) + wxString( branch ) + wxS( ".lock" );
    writeTextFile( lock, wxEmptyString );
    project.Save( history, "(kicad_pcb second)\n" );
    BOOST_REQUIRE( wxRemoveFile( lock ) );

    BOOST_CHECK_MESSAGE( readTextFile( indexPath ) == before, "the failed save was written into the index" );
}


BOOST_AUTO_TEST_CASE( NewDocumentAtAFreedAddressReachesHistory )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_saver_reuse" ) );
    LOCAL_HISTORY              history;

    const int document = 0;
    auto      runs = std::make_shared<int>( 0 );
    auto      saver = [runs]( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool )
    {
        ++( *runs );
        return HISTORY_SAVER_RESULT::Produced;
    };

    auto token = std::make_shared<int>( 0 );
    history.RegisterSaver( &document, saver, token );
    token.reset();

    // The next document is made where the freed one was, before anything pruned it
    auto nextToken = std::make_shared<int>( 0 );
    history.RegisterSaver( &document, saver, nextToken );

    history.RunRegisteredSaversAndCommit( project.m_path, wxS( "Test" ), wxEmptyString );
    history.WaitForPendingSave();

    BOOST_CHECK_EQUAL( *runs, 1 );
}


BOOST_AUTO_TEST_CASE( LostBranchDoesNotRestartTheHistory )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_lost_branch" ) );
    LOCAL_HISTORY              history;

    project.Register( history );
    project.Save( history, "(kicad_pcb first)\n", wxS( "pcb" ) );
    removeBranch( project.m_historyPath );

    project.Save( history, "(kicad_pcb second)\n", wxS( "pcb" ) );
    BOOST_CHECK_MESSAGE( headHash( project.m_historyPath ).empty(), "a save started the history again" );

    BOOST_CHECK( !history.CommitFullProjectSnapshot( project.m_path, wxS( "Full" ) ) );
    BOOST_CHECK_MESSAGE( headHash( project.m_historyPath ).empty(), "a full snapshot started the history again" );
}


// The way out which the notice about a lost history names
BOOST_AUTO_TEST_CASE( RenamingALostHistoryStartsANewOne )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_lost_renamed" ) );
    LOCAL_HISTORY              history;

    const wxString        key = wxS( "local-history:" ) + project.m_path;
    const wxString        store = wxFileName( PATHS::GetUserCachePath(), wxS( "notifications.json" ) ).GetFullPath();
    NOTIFICATIONS_RESTORE restoreStore( store );

    project.Register( history );
    project.Save( history, "(kicad_pcb first)\n", wxS( "pcb" ) );
    removeBranch( project.m_historyPath );

    project.Save( history, "(kicad_pcb second)\n", wxS( "pcb" ) );
    BOOST_CHECK( noticeFor( store, key ).find( project.m_historyPath.ToStdString() ) != std::string::npos );

    BOOST_REQUIRE( wxRenameFile( project.m_historyPath, project.m_historyPath + wxS( "-lost" ), false ) );
    project.Save( history, "(kicad_pcb third)\n", wxS( "pcb" ) );

    BOOST_CHECK( !headHash( project.m_historyPath ).empty() );
    BOOST_CHECK( noticeFor( store, key ).empty() );
}


BOOST_AUTO_TEST_CASE( DiscardOntoALostHistoryIsRefused )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_lost_discard" ) );
    LOCAL_HISTORY              history;

    project.Register( history );
    project.Save( history, "(kicad_pcb first)\n", wxS( "pcb" ) );
    removeBranch( project.m_historyPath );

    BOOST_CHECK( !history.CommitDuplicateOfLastSave( project.m_path, wxS( "pcb" ), wxEmptyString ) );
    BOOST_CHECK( headHash( project.m_historyPath ).empty() );
}


// A HEAD whose commit cannot be read has no time, and was taken as newer than the last save
BOOST_AUTO_TEST_CASE( LostHeadCommitIsNotNewerThanTheLastSave )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_lost_commit" ) );
    LOCAL_HISTORY              history;

    project.Register( history );
    project.Save( history, "(kicad_pcb first)\n", wxS( "pcb" ) );

    const std::string head = headHash( project.m_historyPath );
    BOOST_REQUIRE_EQUAL( head.size(), 40u );

    const std::filesystem::path object = std::filesystem::path( project.m_historyPath.ToStdString() ) / ".git"
                                         / "objects" / head.substr( 0, 2 ) / head.substr( 2 );
    BOOST_REQUIRE( std::filesystem::remove( object ) );

    BOOST_CHECK( !history.HeadNewerThanLastSave( project.m_path ) );
}


// The source of a history entry which cannot be read threw out of the pool task, and no later autosave ran
BOOST_AUTO_TEST_CASE( UnreadableSourceFailsTheSaveAlone )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_unreadable" ) );
    LOCAL_HISTORY              history;

    wxString source = project.m_path; // a folder opens as a file and fails at the first read

    history.RegisterSaver( &source,
                           [&source]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.sourcePath = source;
                               aFileData.push_back( std::move( entry ) );
                               return HISTORY_SAVER_RESULT::Produced;
                           } );

    BOOST_CHECK_NO_THROW( history.RunRegisteredSaversAndCommit( project.m_path, wxS( "Test" ), wxEmptyString ) );
    BOOST_CHECK_NO_THROW( history.WaitForPendingSave() );

    source = project.m_path + wxS( "/p.kicad_pcb" );
    BOOST_CHECK( history.RunRegisteredSaversAndCommit( project.m_path, wxS( "Test" ), wxS( "pcb" ) ) );
    BOOST_CHECK( !headHash( project.m_historyPath ).empty() );
}


// PROJECT::GetProjectPath() ends in a separator, and every sheet in a folder was stored at the history's root
BOOST_AUTO_TEST_CASE( FullSnapshotKeepsSheetFolders )
{
    LIBGIT2_SCOPE              libgit;
    SCOPED_PGM_BACKUP_SETTINGS backupSettings;
    HISTORY_PROJECT            project( wxS( "kicad_qa_sheet_folders" ) );
    LOCAL_HISTORY              history;

    BOOST_REQUIRE( wxFileName::Mkdir( project.m_path + wxS( "/sheets" ) ) );
    writeTextFile( project.m_path + wxS( "/sheets/power.kicad_sch" ), wxS( "(kicad_sch)\n" ) );

    BOOST_REQUIRE( history.CommitFullProjectSnapshot( project.m_path + wxS( "/" ), wxS( "Full" ) ) );

    const std::vector<std::string> paths = headPaths( project.m_historyPath );

    BOOST_CHECK_MESSAGE( std::find( paths.begin(), paths.end(), "sheets/power.kicad_sch" ) != paths.end(),
                         "the sheet is not stored in its folder" );
}


BOOST_AUTO_TEST_SUITE_END()
