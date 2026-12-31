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

/*
 * A volume which cannot sync (some FUSE and network mounts) answers fsync with "not supported", and a save there must
 * still succeed.  A real write error must still fail it.  There is no such volume here, so this program's own fsync
 * stands in front of the C library's and answers as the test says.  That works for the platform library's calls on
 * Linux only.
 */

#ifdef __linux__

#include <boost/test/unit_test.hpp>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <ki_exception.h>
#include <kiplatform/io.h>
#include <richio.h>

#include <wx/ffile.h>

#include <cerrno>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>


namespace
{
int s_fileSyncError = 0;
int s_directorySyncError = 0;
int s_injectedCount = 0;


/** The errors fsync gives for the life of this object; 0 passes the call on. */
struct SYNC_ERRORS
{
    SYNC_ERRORS( int aFileError, int aDirectoryError )
    {
        s_fileSyncError = aFileError;
        s_directorySyncError = aDirectoryError;
        s_injectedCount = 0;
    }

    ~SYNC_ERRORS()
    {
        s_fileSyncError = 0;
        s_directorySyncError = 0;
    }
};


std::string readText( const wxString& aPath )
{
    wxFFile  file( aPath, wxS( "rb" ) );
    wxString text;

    BOOST_REQUIRE( file.IsOpened() && file.ReadAll( &text ) );
    return std::string( text.utf8_str() );
}


void save( const wxString& aPath, const char* aText )
{
    PRETTIFIED_FILE_OUTPUTFORMATTER formatter( aPath );

    formatter.Print( "%s", aText );
    formatter.Finish();
}
} // namespace


// Exported, so that the calls made inside the shared libraries come here too
extern "C" __attribute__( ( visibility( "default" ) ) ) int fsync( int aDescriptor )
{
    using FSYNC = int ( * )( int );
    static const FSYNC real = reinterpret_cast<FSYNC>( dlsym( RTLD_NEXT, "fsync" ) );

    struct stat info;
    const bool  isDirectory = fstat( aDescriptor, &info ) == 0 && S_ISDIR( info.st_mode );
    const int   error = isDirectory ? s_directorySyncError : s_fileSyncError;

    if( error == 0 )
        return real( aDescriptor );

    s_injectedCount++;
    errno = error;
    return -1;
}


BOOST_AUTO_TEST_SUITE( FlushToDisk )


BOOST_AUTO_TEST_CASE( SaveSucceedsOnAVolumeWhichCannotSync )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_flush_unsupported" ) );
    const wxString           path = dir.ChildPathStr( wxS( "file.txt" ) );

    for( int error : { EINVAL, ENOTSUP } )
    {
        BOOST_TEST_CONTEXT( "errno " << error )
        {
            const SYNC_ERRORS errors( error, error );
            wxString          message;

            BOOST_CHECK_NO_THROW( save( path, "(a)" ) );
            BOOST_CHECK( readText( path ).find( "(a)" ) != std::string::npos );
            BOOST_CHECK( KIPLATFORM::IO::AtomicWriteFile( path, "bytes", 5, &message ) );
            BOOST_CHECK_EQUAL( readText( path ), "bytes" );
            BOOST_CHECK_GT( s_injectedCount, 0 );
        }
    }
}


BOOST_AUTO_TEST_CASE( SaveFailsOnAWriteError )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_flush_error" ) );
    const wxString           path = dir.ChildPathStr( wxS( "file.txt" ) );
    wxString                 message;

    BOOST_REQUIRE( KIPLATFORM::IO::AtomicWriteFile( path, "before", 6, &message ) );

    for( int error : { EIO, ENOSPC, EDQUOT } )
    {
        BOOST_TEST_CONTEXT( "errno " << error )
        {
            const SYNC_ERRORS errors( error, 0 );

            BOOST_CHECK_THROW( save( path, "(after)" ), IO_ERROR );
            BOOST_CHECK( !KIPLATFORM::IO::AtomicWriteFile( path, "after", 5, &message ) );
            BOOST_CHECK_EQUAL( readText( path ), "before" );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

#endif // __linux__
