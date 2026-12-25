/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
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

#include <boost/test/unit_test.hpp>

#include <gestfich.h>

#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/utils.h>

#include <atomic>
#include <filesystem>
#include <set>
#include <thread>
#include <vector>

#ifndef __WINDOWS__
#include <wx/scopeguard.h>
#include <sys/stat.h>
#include <unistd.h>
#endif


BOOST_AUTO_TEST_SUITE( ScopedTempPath )


BOOST_AUTO_TEST_CASE( RemovesWhatItCreated )
{
    wxString directory;
    wxString file;

    {
        SCOPED_TEMP_PATH tempDirectory;
        SCOPED_TEMP_PATH tempFile;
        BOOST_REQUIRE( tempDirectory.MakeDirectory( wxS( "kicad_qa_scoped" ) ) );
        BOOST_REQUIRE( tempFile.MakeFile( wxS( "kicad_qa_scoped" ) ) );
        directory = tempDirectory.Path();
        file = tempFile.Path();
        BOOST_CHECK( wxFileName::DirExists( directory ) );
        BOOST_CHECK( wxFileName::FileExists( file ) );

        const wxString nested = directory + wxS( "/nested/child" );
        BOOST_REQUIRE( wxFileName::Mkdir( nested, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );
        wxFFile content( wxFileName( nested, wxS( "content" ) ).GetFullPath(), wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
    }

    BOOST_CHECK( !wxFileName::DirExists( directory ) );
    BOOST_CHECK( !wxFileName::FileExists( file ) );
}


BOOST_AUTO_TEST_CASE( DirectoriesAreUniqueAndCanBePrivate )
{
#ifndef __WINDOWS__
    const mode_t previousMask = umask( 0 );
    wxON_BLOCK_EXIT1( umask, previousMask );
#endif

    SCOPED_TEMP_PATH first;
    SCOPED_TEMP_PATH second;
    BOOST_REQUIRE( first.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );
    BOOST_REQUIRE( second.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );
    BOOST_CHECK( first.Path() != second.Path() );
    BOOST_CHECK( wxFileName::DirExists( first.Path() ) );
    BOOST_CHECK( wxFileName::DirExists( second.Path() ) );

#ifndef __WINDOWS__
    for( const wxString& path : { first.Path(), second.Path() } )
    {
        struct stat status;
        BOOST_REQUIRE_EQUAL( stat( path.fn_str(), &status ), 0 );
        BOOST_CHECK_EQUAL( status.st_mode & 0777, 0700 );
    }
#endif
}


BOOST_AUTO_TEST_CASE( FailedDirectoryCreationLeavesExistingFileAlone )
{
    SCOPED_TEMP_PATH existing;
    BOOST_REQUIRE( existing.MakeFile( wxS( "kicad_qa_scoped" ) ) );

    {
        wxFFile content( existing.Path(), wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
        BOOST_REQUIRE( content.Write( wxS( "keep this file" ) ) );
    }

    {
        wxLogNull        noLog;
        SCOPED_TEMP_PATH failed;
        BOOST_CHECK( !failed.MakeDirectory( existing.Path() + wxS( "/scratch_" ), 0700 ) );
        BOOST_CHECK( failed.Path().IsEmpty() );
    }

    wxFFile  content( existing.Path(), wxS( "r" ) );
    wxString text;
    BOOST_REQUIRE( content.IsOpened() );
    BOOST_REQUIRE( content.ReadAll( &text ) );
    BOOST_CHECK_EQUAL( text.ToStdString(), "keep this file" );
}


#ifndef __WINDOWS__
BOOST_AUTO_TEST_CASE( DirectoryCleanupLeavesSymlinkTargetAlone )
{
    SCOPED_TEMP_PATH outside;
    BOOST_REQUIRE( outside.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );
    const wxString sentinel = wxFileName( outside.Path(), wxS( "sentinel" ) ).GetFullPath();

    {
        wxFFile content( sentinel, wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
        BOOST_REQUIRE( content.Write( wxS( "keep this directory" ) ) );
    }

    wxString scratchPath;

    {
        SCOPED_TEMP_PATH scratch;
        BOOST_REQUIRE( scratch.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );
        scratchPath = scratch.Path();
        const wxString link = wxFileName( scratchPath, wxS( "outside" ) ).GetFullPath();
        BOOST_REQUIRE_EQUAL( symlink( outside.Path().fn_str(), link.fn_str() ), 0 );
    }

    BOOST_CHECK( !wxFileName::DirExists( scratchPath ) );
    BOOST_CHECK( wxFileName::DirExists( outside.Path() ) );
    wxFFile  content( sentinel, wxS( "r" ) );
    wxString text;
    BOOST_REQUIRE( content.IsOpened() );
    BOOST_REQUIRE( content.ReadAll( &text ) );
    BOOST_CHECK_EQUAL( text.ToStdString(), "keep this directory" );
}
#endif


#ifdef __WINDOWS__
// A junction needs no privilege to make, unlike a symbolic link, and is what a Windows user is likely to leave behind
BOOST_AUTO_TEST_CASE( DirectoryCleanupLeavesJunctionTargetAlone )
{
    SCOPED_TEMP_PATH outside;
    BOOST_REQUIRE( outside.MakeDirectory( wxS( "kicad_qa_scoped" ) ) );
    const wxString sentinel = wxFileName( outside.Path(), wxS( "sentinel" ) ).GetFullPath();

    {
        wxFFile content( sentinel, wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
        BOOST_REQUIRE( content.Write( wxS( "keep this directory" ) ) );
    }

    wxString scratchPath;
    wxString link;

    {
        SCOPED_TEMP_PATH scratch;
        BOOST_REQUIRE( scratch.MakeDirectory( wxS( "kicad_qa_scoped" ) ) );
        scratchPath = scratch.Path();
        link = wxFileName( scratchPath, wxS( "outside" ) ).GetFullPath();

        const wxString command = wxString::Format( wxS( "cmd /c mklink /J \"%s\" \"%s\"" ), link, outside.Path() );
        BOOST_REQUIRE_EQUAL( wxExecute( command, wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE ), 0 );
        BOOST_REQUIRE( wxFileName::FileExists( wxFileName( link, wxS( "sentinel" ) ).GetFullPath() ) );
    }

    BOOST_CHECK( !wxFileName::Exists( scratchPath, wxFILE_EXISTS_ANY | wxFILE_EXISTS_NO_FOLLOW ) );
    BOOST_CHECK( wxFileName::DirExists( outside.Path() ) );
    wxFFile  content( sentinel, wxS( "r" ) );
    wxString text;
    BOOST_REQUIRE( content.IsOpened() );
    BOOST_REQUIRE( content.ReadAll( &text ) );
    BOOST_CHECK_EQUAL( text.ToStdString(), "keep this directory" );
}
#endif


// A Git repository's object files are read-only, and a temporary directory may hold one
BOOST_AUTO_TEST_CASE( RemovesReadOnlyFilesInATreeAndOnItsOwn )
{
    namespace fs = std::filesystem;

    wxString directory;
    wxString file;

    {
        SCOPED_TEMP_PATH tempDirectory;
        SCOPED_TEMP_PATH tempFile;
        BOOST_REQUIRE( tempDirectory.MakeDirectory( wxS( "kicad_qa_scoped" ) ) );
        BOOST_REQUIRE( tempFile.MakeFile( wxS( "kicad_qa_scoped" ) ) );
        directory = tempDirectory.Path();
        file = tempFile.Path();

        const wxString objects = directory + wxS( "/.git/objects/ab" );
        BOOST_REQUIRE( wxFileName::Mkdir( objects, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL ) );

        for( const wxString& readOnly : { wxFileName( objects, wxS( "cdef" ) ).GetFullPath(),
                                          wxFileName( directory, wxS( "top" ) ).GetFullPath(), file } )
        {
            {
                wxFFile content( readOnly, wxS( "w" ) );
                BOOST_REQUIRE( content.IsOpened() );
                BOOST_REQUIRE( content.Write( wxS( "read only" ) ) );
            }

            fs::permissions( ToFsPath( readOnly ),
                             fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                             fs::perm_options::remove );
            BOOST_REQUIRE( !wxFileName::IsFileWritable( readOnly ) );
        }
    }

    BOOST_CHECK( !wxFileName::DirExists( directory ) );
    BOOST_CHECK( !wxFileName::FileExists( file ) );
}


// A path that was never made is empty, and removing it must not reach the working directory or anything else
BOOST_AUTO_TEST_CASE( NothingMadeRemovesNothing )
{
    SCOPED_TEMP_PATH workingDirectory;
    BOOST_REQUIRE( workingDirectory.MakeDirectory( wxS( "kicad_qa_scoped" ) ) );
    const wxString sentinel = wxFileName( workingDirectory.Path(), wxS( "sentinel" ) ).GetFullPath();

    {
        wxFFile content( sentinel, wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
    }

    const wxString previousDirectory = wxGetCwd();
    BOOST_REQUIRE( wxSetWorkingDirectory( workingDirectory.Path() ) );

    {
        SCOPED_TEMP_PATH neverMade;
        BOOST_CHECK( neverMade.Path().IsEmpty() );
    }

    {
        wxLogNull        noLog;
        SCOPED_TEMP_PATH failed;
        BOOST_CHECK( !failed.MakeDirectory( workingDirectory.Path() + wxS( "/missing/scratch_" ) ) );
        BOOST_CHECK( failed.Path().IsEmpty() );
    }

    wxSetWorkingDirectory( previousDirectory );
    BOOST_CHECK( wxFileName::FileExists( sentinel ) );
}


namespace
{

wxString readAll( const wxString& aPath )
{
    wxFFile  content( aPath, wxS( "r" ) );
    wxString text;
    BOOST_REQUIRE( content.IsOpened() );
    BOOST_REQUIRE( content.ReadAll( &text ) );
    return text;
}


/// Hands out the given suffixes in order, then a fresh, unused one
std::function<wxString()> suffixes( std::vector<wxString> aList )
{
    return [aList, index = size_t( 0 )]() mutable
    {
        return index < aList.size() ? aList[index++] : wxString::Format( wxS( "fresh%zu" ), index++ );
    };
}

} // namespace


BOOST_AUTO_TEST_CASE( TakenFirstNameFileIsSkippedAndLeftAlone )
{
    SCOPED_TEMP_PATH root;
    BOOST_REQUIRE( root.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );

    const wxString prefix = wxFileName( root.Path(), wxS( "claim_" ) ).GetFullPath();
    const wxString taken = prefix + wxS( "first" );

    {
        wxFFile content( taken, wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
        BOOST_REQUIRE( content.Write( wxS( "not yours" ) ) );
    }

    {
        SCOPED_TEMP_PATH made;
        BOOST_REQUIRE( made.MakeDirectory( prefix, 0700, suffixes( { wxS( "first" ) } ) ) );
        BOOST_CHECK( made.Path() != taken );
        BOOST_CHECK( wxFileName::DirExists( made.Path() ) );
    }

    BOOST_CHECK( wxFileName::FileExists( taken ) );
    BOOST_CHECK_EQUAL( readAll( taken ).ToStdString(), "not yours" );
}


BOOST_AUTO_TEST_CASE( TakenFirstNameDirectoryIsSkippedAndLeftAlone )
{
    SCOPED_TEMP_PATH root;
    BOOST_REQUIRE( root.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );

    const wxString prefix = wxFileName( root.Path(), wxS( "claim_" ) ).GetFullPath();
    const wxString taken = prefix + wxS( "first" );
    const wxString inside = wxFileName( taken, wxS( "keep" ) ).GetFullPath();

    BOOST_REQUIRE( wxFileName::Mkdir( taken, 0700, 0 ) );

    {
        wxFFile content( inside, wxS( "w" ) );
        BOOST_REQUIRE( content.IsOpened() );
        BOOST_REQUIRE( content.Write( wxS( "not yours" ) ) );
    }

    wxString madePath;

    {
        SCOPED_TEMP_PATH made;
        BOOST_REQUIRE( made.MakeDirectory( prefix, 0700, suffixes( { wxS( "first" ), wxS( "first" ) } ) ) );
        madePath = made.Path();
        BOOST_CHECK( madePath != taken );
        BOOST_CHECK( wxFileName::DirExists( madePath ) );
    }

    BOOST_CHECK( !wxFileName::DirExists( madePath ) );
    BOOST_CHECK( wxFileName::DirExists( taken ) );
    BOOST_CHECK_EQUAL( readAll( inside ).ToStdString(), "not yours" );
}


BOOST_AUTO_TEST_CASE( GivesUpAfterBoundedTriesWithoutTouchingWhatIsThere )
{
    SCOPED_TEMP_PATH root;
    BOOST_REQUIRE( root.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );

    const wxString prefix = wxFileName( root.Path(), wxS( "claim_" ) ).GetFullPath();
    const wxString taken = prefix + wxS( "same" );
    BOOST_REQUIRE( wxFileName::Mkdir( taken, 0700, 0 ) );

    int              calls = 0;
    SCOPED_TEMP_PATH made;

    {
        wxLogNull noLog;
        BOOST_CHECK( !made.MakeDirectory( prefix, 0700,
                                          [&]()
                                          {
                                              ++calls;
                                              return wxString( wxS( "same" ) );
                                          } ) );
    }

    BOOST_CHECK( made.Path().IsEmpty() );
    BOOST_CHECK_GT( calls, 1 );
    BOOST_CHECK_LE( calls, 1000 );
    BOOST_CHECK( wxFileName::DirExists( taken ) );
}


BOOST_AUTO_TEST_CASE( OtherErrorsFailAtOnce )
{
    SCOPED_TEMP_PATH root;
    BOOST_REQUIRE( root.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );

    int       calls = 0;
    wxLogNull noLog;

    SCOPED_TEMP_PATH made;
    BOOST_CHECK( !made.MakeDirectory( root.Path() + wxS( "/missing/claim_" ), 0700,
                                      [&]()
                                      {
                                          ++calls;
                                          return wxString( wxS( "x" ) );
                                      } ) );
    BOOST_CHECK_EQUAL( calls, 1 );
}


BOOST_AUTO_TEST_CASE( ConcurrentCallsWithOnePrefixAllSucceedWithDistinctPaths )
{
    constexpr int threadCount = 16;
    constexpr int callsPerThread = 200;

    std::vector<std::vector<wxString>> paths( threadCount );
    std::atomic<int>                   failures{ 0 };
    std::vector<std::thread>           threads;

    // Every directory stays alive until all calls are done, so a repeated name would show up as a repeated path.
    std::vector<std::vector<std::unique_ptr<SCOPED_TEMP_PATH>>> owners( threadCount );

    for( int t = 0; t < threadCount; ++t )
    {
        threads.emplace_back(
                [&, t]()
                {
                    for( int i = 0; i < callsPerThread; ++i )
                    {
                        auto made = std::make_unique<SCOPED_TEMP_PATH>();

                        if( !made->MakeDirectory( wxS( "kicad-odb" ), 0700 ) )
                        {
                            ++failures;
                            continue;
                        }

                        paths[t].push_back( made->Path() );
                        owners[t].push_back( std::move( made ) );
                    }
                } );
    }

    for( std::thread& thread : threads )
        thread.join();

    BOOST_CHECK_EQUAL( failures.load(), 0 );

    std::set<wxString> distinct;
    size_t             total = 0;

    for( const std::vector<wxString>& list : paths )
    {
        total += list.size();
        distinct.insert( list.begin(), list.end() );
    }

    BOOST_CHECK_EQUAL( total, size_t( threadCount ) * callsPerThread );
    BOOST_CHECK_EQUAL( distinct.size(), total );
}


BOOST_AUTO_TEST_CASE( AbsolutePrefixLandsBesideItsTarget )
{
    SCOPED_TEMP_PATH root;
    BOOST_REQUIRE( root.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );

    const wxString target = wxFileName( root.Path(), wxS( "out.odb" ) ).GetFullPath();

    SCOPED_TEMP_PATH made;
    BOOST_REQUIRE( made.MakeDirectory( target + wxS( ".kicad-temp-" ), 0700 ) );

    wxFileName     madeName = wxFileName::DirName( made.Path() );
    const wxString leaf = madeName.GetDirs().back();
    madeName.RemoveLastDir();

    BOOST_CHECK_EQUAL( madeName.GetFullPath().ToStdString(),
                       wxFileName::DirName( root.Path() ).GetFullPath().ToStdString() );
    BOOST_CHECK( leaf.StartsWith( wxS( "out.odb.kicad-temp-" ) ) );
    BOOST_CHECK( leaf.length() >= wxString( wxS( "out.odb.kicad-temp-" ) ).length() + 16 );
    BOOST_CHECK( wxFileName::DirExists( made.Path() ) );
}


BOOST_AUTO_TEST_CASE( PrefixWithoutDirectoryLandsInTheTempDirectory )
{
    SCOPED_TEMP_PATH made;
    BOOST_REQUIRE( made.MakeDirectory( wxS( "kicad_qa_scoped" ), 0700 ) );

    wxFileName actual = wxFileName::DirName( made.Path() );
    wxFileName expected = wxFileName::DirName( wxFileName::GetTempDir() );
    actual.MakeAbsolute();
    expected.MakeAbsolute();

    actual.RemoveLastDir();
    BOOST_CHECK_EQUAL( actual.GetFullPath().ToStdString(), expected.GetFullPath().ToStdString() );
}


BOOST_AUTO_TEST_SUITE_END()
