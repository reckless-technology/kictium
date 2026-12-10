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
 * @file test_local_history_readonly_packs.cpp
 * Local history deletes the read-only files git writes (#558): a superseded pack or a pruned loose object is
 * read-only, which Windows refuses to delete, and wxRemoveFile's own error report is a modal box.  The removal must
 * succeed and log no error on every platform; on Linux and macOS a read-only file is the harmless case.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/unit_test.hpp>

#include <gestfich.h>
#include <local_history.h>
#include <pgm_base.h>
#include <scoped_set_reset.h>
#include <settings/common_settings.h>

#include <git2.h>

#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/log.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>


namespace
{
// single_top initializes libgit2 in the program; the QA harness does not
struct LIBGIT2_SCOPE
{
    LIBGIT2_SCOPE() { git_libgit2_init(); }
    ~LIBGIT2_SCOPE() { git_libgit2_shutdown(); }
};


// Counts the warnings and errors logged while it is the active target, then puts the previous target back
class ERROR_LOG_COUNTER : public wxLog
{
public:
    ERROR_LOG_COUNTER() :
            m_previousTarget( wxLog::SetActiveTarget( this ) ),
            m_wasLoggingEnabled( wxLog::EnableLogging( true ) )
    {
    }

    ~ERROR_LOG_COUNTER() override
    {
        wxLog::EnableLogging( m_wasLoggingEnabled );
        wxLog::SetActiveTarget( m_previousTarget );
    }

    int Count() const { return m_count; }

protected:
    void DoLogRecord( wxLogLevel aLevel, const wxString&, const wxLogRecordInfo& ) override
    {
        if( aLevel <= wxLOG_Warning )
            ++m_count;
    }

private:
    wxLog* m_previousTarget;
    bool   m_wasLoggingEnabled;
    int    m_count = 0;
};


void writeFile( const wxString& aPath, const std::string& aContents )
{
    wxFFile file( aPath, wxS( "wb" ) );
    BOOST_REQUIRE( file.IsOpened() );
    BOOST_REQUIRE( file.Write( aContents.data(), aContents.size() ) == aContents.size() );
    file.Close();
}


// Read-only as git writes it: the read-only attribute on Windows, mode 0444 elsewhere
void makeReadOnly( const wxString& aPath )
{
    std::error_code ec;
    std::filesystem::permissions( ToFsPath( aPath ),
                                  std::filesystem::perms::owner_read | std::filesystem::perms::group_read
                                          | std::filesystem::perms::others_read,
                                  std::filesystem::perm_options::replace, ec );
    BOOST_REQUIRE_MESSAGE( !ec, ec.message() );

    const std::filesystem::perms perms = std::filesystem::status( ToFsPath( aPath ) ).permissions();
    BOOST_REQUIRE( ( perms & std::filesystem::perms::owner_write ) == std::filesystem::perms::none );
}


std::uintmax_t treeBytes( const wxString& aRoot )
{
    std::uintmax_t  total = 0;
    std::error_code ec;

    for( const auto& entry : std::filesystem::recursive_directory_iterator( ToFsPath( aRoot ), ec ) )
    {
        if( entry.is_regular_file( ec ) )
            total += entry.file_size( ec );
    }

    return total;
}
} // namespace


BOOST_AUTO_TEST_SUITE( LocalHistoryReadOnlyPacks )


BOOST_AUTO_TEST_CASE( AReadOnlyFileIsRemovedWithNoErrorLogged )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "kicad_qa_history_readonly" ) );
    const wxString           pack = dir.PathStr() + wxFileName::GetPathSeparator() + wxS( "pack-superseded.pack" );

    writeFile( pack, "PACK" );
    makeReadOnly( pack );

    ERROR_LOG_COUNTER errors;

    BOOST_CHECK( LOCAL_HISTORY::RemoveHistoryFile( pack ) );
    BOOST_CHECK_MESSAGE( !wxFileExists( pack ), "the read-only pack is still there" );
    BOOST_CHECK_EQUAL( errors.Count(), 0 );
}


BOOST_AUTO_TEST_CASE( AMissingFileCountsAsRemoved )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "kicad_qa_history_missing" ) );
    ERROR_LOG_COUNTER        errors;

    BOOST_CHECK( LOCAL_HISTORY::RemoveHistoryFile( dir.PathStr() + wxFileName::GetPathSeparator() + wxS( "none" ) ) );
    BOOST_CHECK_EQUAL( errors.Count(), 0 );
}


// A pack left behind before the fix, read-only, goes at the next compaction, and the compaction logs no error
BOOST_AUTO_TEST_CASE( ACompactionRemovesALeftOverReadOnlyPack )
{
    LIBGIT2_SCOPE libgit;

    SCOPED_SET_RESET<COMMON_SETTINGS::AUTO_BACKUP> restoreBackup( Pgm().GetCommonSettings()->m_Backup );

    COMMON_SETTINGS::AUTO_BACKUP& backup = Pgm().GetCommonSettings()->m_Backup;
    backup.enabled = true;
    backup.format = BACKUP_FORMAT::INCREMENTAL;
    backup.location = BACKUP_LOCATION::PROJECT_DIR;
    backup.limit_total_size = COMMON_SETTINGS::AUTO_BACKUP::UNLIMITED_SIZE;

    KI_TEST::SCOPED_TEMP_DIR project( wxS( "kicad_qa_history_leftover_pack" ) );
    const wxString&          path = project.PathStr();
    const wxString           sep = wxFileName::GetPathSeparator();

    writeFile( path + sep + wxS( "leftover.kicad_pro" ), "{}\n" );
    writeFile( path + sep + wxS( "leftover.kicad_pcb" ), "(kicad_pcb (version 20240108))\n" );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( path, wxS( "Initial" ) ) );

    writeFile( path + sep + wxS( "leftover.kicad_pcb" ), "(kicad_pcb (version 20240108) (net 1))\n" );
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( path, wxS( "Second" ) ) );

    // A pack without its index, which libgit2 never opens, is still listed and superseded like a real one
    const wxString historyDir = path + sep + wxS( ".history" );
    const wxString packDir = historyDir + sep + wxS( ".git" ) + sep + wxS( "objects" ) + sep + wxS( "pack" );
    const wxString leftover = packDir + sep + wxS( "pack-" ) + wxString( '0', 40 ) + wxS( ".pack" );

    BOOST_REQUIRE( wxFileName::Mkdir( packDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );
    writeFile( leftover, std::string( 1024 * 1024, 'x' ) );
    makeReadOnly( leftover );

    // Just over the limit, so the compaction runs and removing the leftover brings the history back under it
    const std::uintmax_t limit = treeBytes( historyDir ) - 1;

    ERROR_LOG_COUNTER errors;

    BOOST_CHECK( history.EnforceSizeLimit( path, static_cast<size_t>( limit ) ) );
    BOOST_CHECK_MESSAGE( !wxFileExists( leftover ), "the left-over read-only pack survived the compaction" );
    BOOST_CHECK_EQUAL( errors.Count(), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
