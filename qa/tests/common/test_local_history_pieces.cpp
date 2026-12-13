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
 * @file test_local_history_pieces.cpp
 * The local history commits a file handed over as pieces (#554): the pool task joins them, a saver may answer that it
 * has nothing to save or is not ready, and the recovery files of the ZIP backup format are written by the same task.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/unit_test.hpp>

#include <io/kicad/kicad_io_utils.h>
#include <local_history.h>
#include <pgm_base.h>
#include <project.h>
#include <richio.h>
#include <scoped_set_reset.h>
#include <settings/common_settings.h>
#include <settings/settings_manager.h>

#include <git2.h>

#include <wx/ffile.h>
#include <wx/filefn.h>
#include <wx/filename.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <vector>


namespace
{
// single_top initializes libgit2 in the program; the QA harness does not
struct LIBGIT2_SCOPE
{
    LIBGIT2_SCOPE() { git_libgit2_init(); }
    ~LIBGIT2_SCOPE() { git_libgit2_shutdown(); }
};


struct SCOPED_BACKUP_SETTINGS
{
    SCOPED_BACKUP_SETTINGS( BACKUP_FORMAT aFormat ) :
            m_restore( Pgm().GetCommonSettings()->m_Backup )
    {
        COMMON_SETTINGS::AUTO_BACKUP& backup = Pgm().GetCommonSettings()->m_Backup;
        backup.enabled = true;
        backup.format = aFormat;
        backup.location = BACKUP_LOCATION::PROJECT_DIR;
        backup.backup_on_autosave = false;
        backup.limit_total_files = 0;
        backup.limit_daily_files = 0;
        backup.min_interval = 0;
        backup.limit_total_size = COMMON_SETTINGS::AUTO_BACKUP::UNLIMITED_SIZE;
    }

    SCOPED_SET_RESET<COMMON_SETTINGS::AUTO_BACKUP> m_restore;
};


struct SCOPED_PROJECT_LOAD
{
    SCOPED_PROJECT_LOAD( SETTINGS_MANAGER& aManager, const wxString& aProjectFile ) :
            m_manager( aManager )
    {
        m_manager.LoadProject( aProjectFile.ToStdString() );
    }

    ~SCOPED_PROJECT_LOAD() { m_manager.UnloadProject( &m_manager.Prj(), false ); }

    SETTINGS_MANAGER& m_manager;
};


void writeFile( const wxString& aPath, const std::string& aContents )
{
    wxFFile file( aPath, wxS( "wb" ) );
    BOOST_REQUIRE( file.IsOpened() );
    BOOST_REQUIRE( file.Write( aContents.data(), aContents.size() ) == aContents.size() );
    file.Close();
}


std::string readFile( const wxString& aPath )
{
    wxFFile file( aPath, wxS( "rb" ) );
    BOOST_REQUIRE( file.IsOpened() );

    std::string contents( static_cast<size_t>( file.Length() ), '\0' );
    BOOST_REQUIRE( file.Read( contents.data(), contents.size() ) == contents.size() );
    return contents;
}


// A small board-shaped file, long enough that Prettify has lines to rewrite
std::string sampleDocument()
{
    std::string text = "(kicad_pcb (version 20240108) (generator \"test\")\n";

    for( int i = 0; i < 40; ++i )
    {
        text += "(segment (start " + std::to_string( i ) + " 0) (end " + std::to_string( i )
                + " 10) (width 0.2) "
                  "(layer \"F.Cu\") (net 1) (uuid \"00000000-0000-0000-0000-0000000000"
                + std::to_string( 10 + i ) + "\"))\n";
    }

    return text + ")\n";
}


// The sample cut at awkward offsets, so that a join that mishandled a boundary would show
std::vector<std::string> cutIntoPieces( const std::string& aText )
{
    std::vector<std::string> pieces;
    size_t                   at = 0;
    size_t                   length = 1;

    while( at < aText.size() )
    {
        pieces.push_back( aText.substr( at, length ) );
        at += length;
        length = length * 3 + 1;
    }

    return pieces;
}


// A piece whose text is made when the pool thread asks, as the cache's deferred pieces are
class COUNTED_DEFERRED_TEXT : public HISTORY_DEFERRED_TEXT
{
public:
    COUNTED_DEFERRED_TEXT( std::string aText, std::shared_ptr<std::atomic<int>> aCalls ) :
            m_text( std::move( aText ) ),
            m_calls( std::move( aCalls ) )
    {
    }

    const std::string& Text() const override
    {
        ++*m_calls;
        m_threadId = std::this_thread::get_id();
        return m_text;
    }

    mutable std::thread::id m_threadId;

private:
    std::string                       m_text;
    std::shared_ptr<std::atomic<int>> m_calls;
};


std::vector<HISTORY_PIECE> piecesOf( const std::string& aText )
{
    std::vector<HISTORY_PIECE> pieces;

    for( const std::string& cut : cutIntoPieces( aText ) )
        pieces.emplace_back( std::make_shared<const std::string>( cut ) );

    return pieces;
}


struct PROJECT_DIR
{
    PROJECT_DIR( const wxString& aName ) :
            m_dir( aName )
    {
        writeFile( Path( wxS( "p.kicad_pro" ) ), "{}\n" );
        writeFile( Path( wxS( "p.kicad_pcb" ) ), "(kicad_pcb (version 20240108))\n" );
    }

    wxString Path( const wxString& aName ) const { return m_dir.PathStr() + wxFileName::GetPathSeparator() + aName; }
    wxString Root() const { return m_dir.PathStr(); }

    KI_TEST::SCOPED_TEMP_DIR m_dir;
};


// The blob id of a path in the commit HEAD names of the history under a project, or empty when there is none
std::string headBlobId( const wxString& aProjectPath, const char* aRelativePath )
{
    const wxString historyPath = aProjectPath + wxFileName::GetPathSeparator() + wxS( ".history" );

    git_repository* repo = nullptr;

    if( git_repository_open( &repo, historyPath.utf8_str() ) != 0 )
        return {};

    std::string id;
    git_object* object = nullptr;

    if( git_revparse_single( &object, repo, "HEAD" ) == 0 )
    {
        git_tree*   tree = nullptr;
        git_commit* commit = reinterpret_cast<git_commit*>( object );

        if( git_commit_tree( &tree, commit ) == 0 )
        {
            if( const git_tree_entry* entry = git_tree_entry_byname( tree, aRelativePath ) )
                id = git_oid_tostr_s( git_tree_entry_id( entry ) );

            git_tree_free( tree );
        }

        git_object_free( object );
    }

    git_repository_free( repo );
    return id;
}


// The messages of the history's commits, newest first
std::vector<std::string> commitMessages( const wxString& aProjectPath )
{
    std::vector<std::string> messages;
    const wxString           historyPath = aProjectPath + wxFileName::GetPathSeparator() + wxS( ".history" );

    git_repository* repo = nullptr;

    if( git_repository_open( &repo, historyPath.utf8_str() ) != 0 )
        return messages;

    git_revwalk* walk = nullptr;
    git_revwalk_new( &walk, repo );
    git_revwalk_push_head( walk );

    git_oid id;

    while( git_revwalk_next( &id, walk ) == 0 )
    {
        git_commit* commit = nullptr;

        if( git_commit_lookup( &commit, repo, &id ) == 0 )
        {
            messages.push_back( git_commit_summary( commit ) );
            git_commit_free( commit );
        }
    }

    git_revwalk_free( walk );
    git_repository_free( repo );
    return messages;
}


HISTORY_SAVER saverOf( const std::function<void( HISTORY_FILE_DATA& )>& aFill )
{
    return [aFill]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
    {
        HISTORY_FILE_DATA entry;
        entry.relativePath = wxS( "p.kicad_pcb" );
        aFill( entry );
        aFileData.push_back( std::move( entry ) );
        return HISTORY_SAVER_RESULT::Produced;
    };
}
} // namespace


BOOST_AUTO_TEST_SUITE( LocalHistoryPieces )


// Section 8, test 4: a commit made from pieces holds the very blob a commit from the joined string holds
BOOST_AUTO_TEST_CASE( ACommitFromPiecesHasTheBlobOfTheJoinedString )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );

    const std::string document = sampleDocument();

    for( const bool isPrettified : { false, true } )
    {
        PROJECT_DIR fromPieces( wxS( "kicad_qa_pieces_pieces" ) );
        PROJECT_DIR fromString( wxS( "kicad_qa_pieces_string" ) );

        auto calls = std::make_shared<std::atomic<int>>( 0 );

        LOCAL_HISTORY piecesHistory;
        LOCAL_HISTORY stringHistory;

        // Half of the pieces exist already, the last is made on the pool thread
        piecesHistory.RegisterSaver( &piecesHistory, saverOf(
                                                             [&]( HISTORY_FILE_DATA& aEntry )
                                                             {
                                                                 aEntry.pieces = piecesOf( document.substr( 0, 400 ) );
                                                                 aEntry.pieces.emplace_back(
                                                                         std::make_shared<const COUNTED_DEFERRED_TEXT>(
                                                                                 document.substr( 400 ), calls ) );
                                                                 aEntry.prettify = isPrettified;
                                                             } ) );

        stringHistory.RegisterSaver( &stringHistory, saverOf(
                                                             [&]( HISTORY_FILE_DATA& aEntry )
                                                             {
                                                                 aEntry.content = document;
                                                                 aEntry.prettify = isPrettified;
                                                             } ) );

        BOOST_REQUIRE( piecesHistory.RunRegisteredSaversAndCommit( fromPieces.Root(), wxS( "Autosave" ) ) );
        BOOST_REQUIRE( stringHistory.RunRegisteredSaversAndCommit( fromString.Root(), wxS( "Autosave" ) ) );
        piecesHistory.WaitForPendingSave();
        stringHistory.WaitForPendingSave();

        const std::string piecesBlob = headBlobId( fromPieces.Root(), "p.kicad_pcb" );

        BOOST_CHECK_MESSAGE( !piecesBlob.empty(), "the pieces made no commit (prettify " << isPrettified << ")" );
        BOOST_CHECK_EQUAL( piecesBlob, headBlobId( fromString.Root(), "p.kicad_pcb" ) );
        BOOST_CHECK_EQUAL( calls->load(), 1 );

        piecesHistory.UnregisterSaver( &piecesHistory );
        stringHistory.UnregisterSaver( &stringHistory );
    }
}


// A saver that is not ready commits nothing: HEAD stays where it was, whatever the other savers produced
BOOST_AUTO_TEST_CASE( ANotReadyAutosaveCommitsNothingAndTheRetryCommits )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_not_ready" ) );

    LOCAL_HISTORY history;

    BOOST_REQUIRE( history.CommitFullProjectSnapshot( project.Root(), wxS( "Initial" ) ) );
    const wxString headBefore = history.GetHeadHash( project.Root() );
    BOOST_REQUIRE( !headBefore.IsEmpty() );

    auto isReady = std::make_shared<std::atomic<bool>>( false );
    auto calls = std::make_shared<std::atomic<int>>( 0 );
    auto askedToComplete = std::make_shared<std::atomic<bool>>( false );

    history.RegisterSaver( &history,
                           saverOf(
                                   [&]( HISTORY_FILE_DATA& aEntry )
                                   {
                                       aEntry.pieces.emplace_back( std::make_shared<const COUNTED_DEFERRED_TEXT>(
                                               "(kicad_pcb (version 20240108) (edited yes))\n", calls ) );
                                   } ) );

    int notReadyKey = 0;
    history.RegisterSaver(
            &notReadyKey,
            [isReady, askedToComplete]( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool aMustComplete )
            {
                *askedToComplete = aMustComplete;
                return *isReady ? HISTORY_SAVER_RESULT::NothingToSave : HISTORY_SAVER_RESULT::NotReady;
            } );

    bool isNotReady = false;

    BOOST_CHECK(
            !history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();

    BOOST_CHECK( isNotReady );
    BOOST_CHECK( !*askedToComplete );
    BOOST_CHECK_EQUAL( history.GetHeadHash( project.Root() ), headBefore );
    BOOST_CHECK_EQUAL( calls->load(), 0 );

    // The retry, a second later in the editor
    *isReady = true;
    isNotReady = true;

    BOOST_CHECK(
            history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();

    BOOST_CHECK( !isNotReady );
    BOOST_CHECK( history.GetHeadHash( project.Root() ) != headBefore );
    BOOST_CHECK_EQUAL( calls->load(), 1 );

    history.UnregisterSaver( &history );
    history.UnregisterSaver( &notReadyKey );
}


// An explicit save asks every saver to complete, and a saver that answers not ready anyway cannot stop it
BOOST_AUTO_TEST_CASE( AnExplicitSaveAsksSaversToCompleteAndCommitsRegardless )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_explicit" ) );

    LOCAL_HISTORY history;

    auto askedToComplete = std::make_shared<std::atomic<bool>>( false );

    history.RegisterSaver( &history, saverOf(
                                             [&]( HISTORY_FILE_DATA& aEntry )
                                             {
                                                 aEntry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
                                             } ) );

    int otherKey = 0;
    history.RegisterSaver( &otherKey,
                           [askedToComplete]( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool aMustComplete )
                           {
                               *askedToComplete = aMustComplete;
                               return HISTORY_SAVER_RESULT::NotReady;
                           } );

    bool isNotReady = true;

    BOOST_CHECK( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "PCB Save" ), wxS( "pcb" ), &isNotReady ) );

    BOOST_CHECK( *askedToComplete );
    BOOST_CHECK( !isNotReady );
    BOOST_CHECK( !headBlobId( project.Root(), "p.kicad_pcb" ).empty() );

    history.UnregisterSaver( &history );
    history.UnregisterSaver( &otherKey );
}


// A document that is unchanged is not handed over again: no commit, and none of its text is made or hashed
BOOST_AUTO_TEST_CASE( AnUnchangedDocumentIsNotHandedOverAgain )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_unchanged" ) );

    LOCAL_HISTORY history;

    auto calls = std::make_shared<std::atomic<int>>( 0 );
    auto handedOver = std::make_shared<std::atomic<int>>( 0 );

    history.RegisterSaver( &history,
                           [calls, handedOver]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               // The first call hands the document over; later ones find it unchanged
                               if( ( *handedOver )++ > 0 )
                                   return HISTORY_SAVER_RESULT::NothingToSave;

                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.pieces.emplace_back( std::make_shared<const COUNTED_DEFERRED_TEXT>(
                                       "(kicad_pcb (version 20240108) (edited yes))\n", calls ) );
                               aFileData.push_back( std::move( entry ) );
                               return HISTORY_SAVER_RESULT::Produced;
                           } );

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
    history.WaitForPendingSave();

    const std::string blob = headBlobId( project.Root(), "p.kicad_pcb" );
    const size_t      commits = commitMessages( project.Root() ).size();

    BOOST_REQUIRE( !blob.empty() );
    BOOST_CHECK_EQUAL( calls->load(), 1 );

    // The cycle finds nothing to save: it returns at once, starts no task and makes no commit
    for( int cycle = 0; cycle < 3; ++cycle )
    {
        BOOST_CHECK( !history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
        history.WaitForPendingSave();
    }

    BOOST_CHECK_EQUAL( *handedOver, 4 );
    BOOST_CHECK_EQUAL( calls->load(), 1 );
    BOOST_CHECK_EQUAL( commitMessages( project.Root() ).size(), commits );
    BOOST_CHECK_EQUAL( headBlobId( project.Root(), "p.kicad_pcb" ), blob );

    history.UnregisterSaver( &history );
}


// A hand-over is not a commit.  A cycle dropped after the saver ran, and a commit that fails after the text was joined,
// leave the hand-over unstored, so the saver offers the document again and the edit reaches the history
BOOST_AUTO_TEST_CASE( AHandOverCountsOnlyOnceTheHistoryStoresIt )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_stored" ) );

    LOCAL_HISTORY history;

    const uint64_t    changeCount = 7;
    HISTORY_HAND_OVER handOver;
    auto              calls = std::make_shared<std::atomic<int>>( 0 );
    int               handedOver = 0;
    bool              isOtherReady = false;
    bool              isFailing = false;

    // The history asks its savers in the order of their keys, and a not-ready answer ends the cycle: the document's
    // saver is keyed first, so the cycle is dropped after it ran
    const char saverKeys[2] = {};

    history.RegisterSaver( &saverKeys[0],
                           [&]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               if( handOver.IsStored( changeCount ) )
                                   return HISTORY_SAVER_RESULT::NothingToSave;

                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.pieces.emplace_back( std::make_shared<const COUNTED_DEFERRED_TEXT>(
                                       "(kicad_pcb (version 20240108) (edited yes))\n", calls ) );
                               handOver.Record( entry, changeCount );
                               aFileData.push_back( std::move( entry ) );
                               ++handedOver;

                               // A second file that cannot be read fails the commit after the first was joined
                               if( isFailing )
                               {
                                   HISTORY_FILE_DATA missing;
                                   missing.relativePath = wxS( "p.kicad_sch" );
                                   missing.sourcePath = project.Path( wxS( "no such file.kicad_sch" ) );
                                   aFileData.push_back( std::move( missing ) );
                               }

                               return HISTORY_SAVER_RESULT::Produced;
                           } );
    history.RegisterSaver( &saverKeys[1],
                           [&]( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool )
                           {
                               return isOtherReady ? HISTORY_SAVER_RESULT::NothingToSave
                                                   : HISTORY_SAVER_RESULT::NotReady;
                           } );

    // Dropped after the saver ran: nothing is joined or committed, and the hand-over is not stored
    bool isNotReady = false;
    BOOST_CHECK(
            !history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();
    BOOST_CHECK( isNotReady );
    BOOST_CHECK_EQUAL( handedOver, 1 );
    BOOST_CHECK_EQUAL( calls->load(), 0 );
    BOOST_CHECK( !handOver.IsStored( changeCount ) );
    BOOST_CHECK( headBlobId( project.Root(), "p.kicad_pcb" ).empty() );

    // Failed after the join: the text was asked for, but the hand-over is not stored
    isOtherReady = true;
    isFailing = true;
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
    history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( handedOver, 2 );
    BOOST_CHECK_EQUAL( calls->load(), 1 );
    BOOST_CHECK( !handOver.IsStored( changeCount ) );
    BOOST_CHECK( headBlobId( project.Root(), "p.kicad_pcb" ).empty() );

    // Offered again, it is committed and stored
    isFailing = false;
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
    history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( handedOver, 3 );
    BOOST_CHECK( handOver.IsStored( changeCount ) );
    BOOST_CHECK( !headBlobId( project.Root(), "p.kicad_pcb" ).empty() );

    // Now it is unchanged since a stored hand-over: nothing to save, and no commit
    const size_t commits = commitMessages( project.Root() ).size();
    BOOST_CHECK( !history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
    history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( handedOver, 3 );
    BOOST_CHECK_EQUAL( commitMessages( project.Root() ).size(), commits );

    // A later hand-over of a changed document is not stored by the earlier one's store
    BOOST_CHECK( !handOver.IsStored( changeCount + 1 ) );

    history.UnregisterSaver( &saverKeys[0] );
    history.UnregisterSaver( &saverKeys[1] );
}


// The pieces are joined on the pool thread, never on the thread that handed them over
BOOST_AUTO_TEST_CASE( ThePiecesAreJoinedOnThePoolThread )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_thread" ) );

    LOCAL_HISTORY history;

    auto calls = std::make_shared<std::atomic<int>>( 0 );
    auto text = std::make_shared<const COUNTED_DEFERRED_TEXT>( "(kicad_pcb (version 20240108) (late yes))\n", calls );

    history.RegisterSaver( &history, saverOf(
                                             [&]( HISTORY_FILE_DATA& aEntry )
                                             {
                                                 aEntry.pieces.emplace_back( text );
                                             } ) );

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
    history.WaitForPendingSave();

    BOOST_CHECK_EQUAL( calls->load(), 1 );
    BOOST_CHECK( text->m_threadId != std::this_thread::get_id() );

    history.UnregisterSaver( &history );
}


// Two autosaves and a manual save commit in that order, and the manual save's blob is the file it wrote
BOOST_AUTO_TEST_CASE( TwoAutosavesAndAManualSaveCommitInOrder )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_order" ) );

    LOCAL_HISTORY history;

    std::string document = "(kicad_pcb (version 20240108) (step 1))\n";

    history.RegisterSaver( &history, saverOf(
                                             [&]( HISTORY_FILE_DATA& aEntry )
                                             {
                                                 aEntry.pieces = piecesOf( document );
                                             } ) );

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "First autosave" ) ) );
    history.WaitForPendingSave();

    document = "(kicad_pcb (version 20240108) (step 2))\n";
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Second autosave" ) ) );
    history.WaitForPendingSave();

    document = "(kicad_pcb (version 20240108) (step 3))\n";
    writeFile( project.Path( wxS( "p.kicad_pcb" ) ), document );
    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "PCB Save" ), wxS( "pcb" ) ) );

    const std::vector<std::string> messages = commitMessages( project.Root() );

    BOOST_REQUIRE_GE( messages.size(), 3u );
    BOOST_CHECK_EQUAL( messages[0], "PCB Save" );
    BOOST_CHECK_EQUAL( messages[1], "Second autosave" );
    BOOST_CHECK_EQUAL( messages[2], "First autosave" );

    // The blob of the explicit save is the file on disk
    git_oid           onDisk;
    const std::string bytes = readFile( project.Path( wxS( "p.kicad_pcb" ) ) );
    BOOST_REQUIRE_EQUAL( git_odb_hash( &onDisk, bytes.data(), bytes.size(), GIT_OBJECT_BLOB ), 0 );
    BOOST_CHECK_EQUAL( headBlobId( project.Root(), "p.kicad_pcb" ), std::string( git_oid_tostr_s( &onDisk ) ) );

    history.UnregisterSaver( &history );
}


// ZIP mode writes the recovery file it always wrote, now from the pool task
BOOST_AUTO_TEST_CASE( ZipModeWritesTheSameRecoveryFileFromPieces )
{
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::ZIP );

    const std::string document = sampleDocument();
    std::string       prettified = document;
    KICAD_FORMAT::Prettify( prettified );
    KICAD_FORMAT::ToTextModeLineEndings( prettified ); // as a save writes it

    for( const bool isPrettified : { false, true } )
    {
        PROJECT_DIR fromPieces( wxS( "kicad_qa_pieces_zip_pieces" ) );
        PROJECT_DIR fromString( wxS( "kicad_qa_pieces_zip_string" ) );

        SETTINGS_MANAGER& manager = Pgm().GetSettingsManager();
        LOCAL_HISTORY     piecesHistory;
        LOCAL_HISTORY     stringHistory;

        piecesHistory.RegisterSaver( &piecesHistory, saverOf(
                                                             [&]( HISTORY_FILE_DATA& aEntry )
                                                             {
                                                                 aEntry.pieces = piecesOf( document );
                                                                 aEntry.prettify = isPrettified;
                                                             } ) );
        stringHistory.RegisterSaver( &stringHistory, saverOf(
                                                             [&]( HISTORY_FILE_DATA& aEntry )
                                                             {
                                                                 aEntry.content = document;
                                                                 aEntry.prettify = isPrettified;
                                                             } ) );

        {
            SCOPED_PROJECT_LOAD loaded( manager, fromPieces.Path( wxS( "p.kicad_pro" ) ) );
            BOOST_REQUIRE( piecesHistory.RunRegisteredSaversAsAutosaveFiles( fromPieces.Root() ) );
            piecesHistory.WaitForPendingSave();
        }

        {
            SCOPED_PROJECT_LOAD loaded( manager, fromString.Path( wxS( "p.kicad_pro" ) ) );
            BOOST_REQUIRE( stringHistory.RunRegisteredSaversAsAutosaveFiles( fromString.Root() ) );
            stringHistory.WaitForPendingSave();
        }

        const wxString piecesFile = fromPieces.Path( wxS( "_autosave-p.kicad_pcb" ) );
        const wxString stringFile = fromString.Path( wxS( "_autosave-p.kicad_pcb" ) );

        BOOST_REQUIRE( wxFileExists( piecesFile ) );
        BOOST_REQUIRE( wxFileExists( stringFile ) );
        BOOST_CHECK( readFile( piecesFile ) == readFile( stringFile ) );
        BOOST_CHECK( readFile( piecesFile ) == ( isPrettified ? prettified : document ) );

        piecesHistory.UnregisterSaver( &piecesHistory );
        stringHistory.UnregisterSaver( &stringHistory );
    }
}


// A saver that is not ready, or has nothing, writes no recovery file in ZIP mode either
BOOST_AUTO_TEST_CASE( ZipModeWritesNothingForANotReadyOrUnchangedDocument )
{
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::ZIP );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_zip_not_ready" ) );

    SETTINGS_MANAGER&   manager = Pgm().GetSettingsManager();
    SCOPED_PROJECT_LOAD loaded( manager, project.Path( wxS( "p.kicad_pro" ) ) );

    LOCAL_HISTORY history;
    auto          answer = std::make_shared<HISTORY_SAVER_RESULT>( HISTORY_SAVER_RESULT::NotReady );

    history.RegisterSaver( &history,
                           [answer]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
                               aFileData.push_back( std::move( entry ) );
                               return *answer;
                           } );

    bool isNotReady = false;

    BOOST_CHECK( !history.RunRegisteredSaversAsAutosaveFiles( project.Root(), &isNotReady ) );
    history.WaitForPendingSave();
    BOOST_CHECK( isNotReady );
    BOOST_CHECK( !wxFileExists( project.Path( wxS( "_autosave-p.kicad_pcb" ) ) ) );

    *answer = HISTORY_SAVER_RESULT::NothingToSave;
    BOOST_CHECK( !history.RunRegisteredSaversAsAutosaveFiles( project.Root(), &isNotReady ) );
    history.WaitForPendingSave();
    BOOST_CHECK( !isNotReady );
    BOOST_CHECK( !wxFileExists( project.Path( wxS( "_autosave-p.kicad_pcb" ) ) ) );

    history.UnregisterSaver( &history );
}


// In ZIP mode a hand-over is stored once its recovery file is written
BOOST_AUTO_TEST_CASE( ZipModeStoresAHandOverOnceItsFileIsWritten )
{
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::ZIP );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_zip_stored" ) );

    SETTINGS_MANAGER&   manager = Pgm().GetSettingsManager();
    SCOPED_PROJECT_LOAD loaded( manager, project.Path( wxS( "p.kicad_pro" ) ) );

    LOCAL_HISTORY     history;
    HISTORY_HAND_OVER handOver;

    history.RegisterSaver( &history,
                           [&]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
                               handOver.Record( entry, 1 );
                               aFileData.push_back( std::move( entry ) );
                               return HISTORY_SAVER_RESULT::Produced;
                           } );

    BOOST_REQUIRE( history.RunRegisteredSaversAsAutosaveFiles( project.Root() ) );
    history.WaitForPendingSave();
    BOOST_CHECK( wxFileExists( project.Path( wxS( "_autosave-p.kicad_pcb" ) ) ) );
    BOOST_CHECK( handOver.IsStored( 1 ) );

    history.UnregisterSaver( &history );
}


// A prettified hand-over is stored byte for byte as a save writes the file, on every platform: in text mode, so on
// Windows with CRLF (issue 611)
BOOST_AUTO_TEST_CASE( APrettifiedHandOverIsStoredAsASaveWritesIt )
{
    LIBGIT2_SCOPE            libgit;
    SCOPED_BACKUP_SETTINGS   backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR              project( wxS( "kicad_qa_pieces_as_saved" ) );
    KI_TEST::SCOPED_TEMP_DIR elsewhere( wxS( "kicad_qa_pieces_as_saved_file" ) );

    const std::string document = sampleDocument();
    const wxString    savedPath = elsewhere.PathStr() + wxFileName::GetPathSeparator() + wxS( "p.kicad_pcb" );

    {
        PRETTIFIED_FILE_OUTPUTFORMATTER formatter( savedPath );
        formatter.Print( "%s", document.c_str() );
        formatter.Finish();
    }

    const std::string saved = readFile( savedPath );

    LOCAL_HISTORY history;
    history.RegisterSaver( &history, saverOf(
                                             [&]( HISTORY_FILE_DATA& aEntry )
                                             {
                                                 aEntry.pieces = piecesOf( document );
                                                 aEntry.prettify = true;
                                             } ) );

    BOOST_REQUIRE( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ) ) );
    history.WaitForPendingSave();

    git_oid id;
    BOOST_REQUIRE_EQUAL( git_odb_hash( &id, saved.data(), saved.size(), GIT_OBJECT_BLOB ), 0 );
    BOOST_CHECK_EQUAL( headBlobId( project.Root(), "p.kicad_pcb" ), std::string( git_oid_tostr_s( &id ) ) );

    history.UnregisterSaver( &history );
}


// A file the history reads from disk is stored as it is, whatever git is told: a user's core.autocrlf, or the
// project's own .gitattributes, since the project folder is the history repository's work tree (issue 611)
BOOST_AUTO_TEST_CASE( AFileFromDiskIsStoredAsItIsWhateverGitIsTold )
{
    LIBGIT2_SCOPE            libgit;
    SCOPED_BACKUP_SETTINGS   backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR              project( wxS( "kicad_qa_history_as_it_is" ) );
    KI_TEST::SCOPED_TEMP_DIR home( wxS( "kicad_qa_history_as_it_is_home" ) );

    // In place of the user's own global config: one that converts line endings on the way in
    writeFile( home.PathStr() + wxFileName::GetPathSeparator() + wxS( ".gitconfig" ), "[core]\n\tautocrlf = true\n" );
    BOOST_REQUIRE_EQUAL(
            git_libgit2_opts( GIT_OPT_SET_SEARCH_PATH, GIT_CONFIG_LEVEL_GLOBAL, home.PathStr().utf8_string().c_str() ),
            0 );

    struct DEFAULT_SEARCH_PATH_AFTER
    {
        ~DEFAULT_SEARCH_PATH_AFTER() { git_libgit2_opts( GIT_OPT_SET_SEARCH_PATH, GIT_CONFIG_LEVEL_GLOBAL, nullptr ); }
    } defaultAfter;

    writeFile( project.Path( wxS( ".gitattributes" ) ), "* text eol=lf\n" );

    const std::string bytes = "(kicad_pcb\r\n\t(version 20240108)\r\n)\r\n";
    writeFile( project.Path( wxS( "p.kicad_pcb" ) ), bytes );

    LOCAL_HISTORY history;
    BOOST_REQUIRE( history.CommitFullProjectSnapshot( project.Root(), wxS( "Initial" ) ) );

    git_oid id;
    BOOST_REQUIRE_EQUAL( git_odb_hash( &id, bytes.data(), bytes.size(), GIT_OBJECT_BLOB ), 0 );
    BOOST_CHECK_EQUAL( headBlobId( project.Root(), "p.kicad_pcb" ), std::string( git_oid_tostr_s( &id ) ) );
}


// The documents run first, in the order they registered (never in the order of their addresses), and the always-ready
// savers last: an autosave a document is not ready for costs no always-ready saver's work (#554).  An explicit save
// still asks every saver.
BOOST_AUTO_TEST_CASE( AnAutosaveADocumentIsNotReadyForRunsNoAlwaysReadySaver )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_saver_order" ) );

    LOCAL_HISTORY history;

    auto alwaysReadyCalls = std::make_shared<std::atomic<int>>( 0 );
    auto laterDocumentCalls = std::make_shared<std::atomic<int>>( 0 );
    auto isReady = std::make_shared<std::atomic<bool>>( false );

    // Registered first, as the project's saver is, before any document
    int alwaysReadyKey = 0;
    history.RegisterSaver(
            &alwaysReadyKey,
            [alwaysReadyCalls]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
            {
                ++*alwaysReadyCalls;
                HISTORY_FILE_DATA entry;
                entry.relativePath = wxS( "p.kicad_pro" );
                entry.content = "{ \"edited\": true }\n";
                aFileData.push_back( std::move( entry ) );
                return HISTORY_SAVER_RESULT::Produced;
            },
            {}, true );

    // Two documents whose addresses run against their registration: the one registered first is the one not ready
    int documentKeys[2] = { 0, 0 };
    history.RegisterSaver( &documentKeys[1],
                           [isReady]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                           {
                               if( !*isReady )
                                   return HISTORY_SAVER_RESULT::NotReady;

                               HISTORY_FILE_DATA entry;
                               entry.relativePath = wxS( "p.kicad_pcb" );
                               entry.content = "(kicad_pcb (version 20240108) (edited yes))\n";
                               aFileData.push_back( std::move( entry ) );
                               return HISTORY_SAVER_RESULT::Produced;
                           } );
    history.RegisterSaver( &documentKeys[0],
                           [laterDocumentCalls]( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool )
                           {
                               ++*laterDocumentCalls;
                               return HISTORY_SAVER_RESULT::NothingToSave;
                           } );

    bool isNotReady = false;

    BOOST_CHECK(
            !history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();

    BOOST_CHECK( isNotReady );
    BOOST_CHECK_EQUAL( alwaysReadyCalls->load(), 0 );
    BOOST_CHECK_EQUAL( laterDocumentCalls->load(), 0 );

    // An explicit save asks every saver, the not-ready document included
    BOOST_CHECK( history.RunRegisteredSaversAndCommit( project.Root(), wxS( "PCB Save" ), wxS( "pcb" ), &isNotReady ) );
    BOOST_CHECK_EQUAL( alwaysReadyCalls->load(), 1 );
    BOOST_CHECK_EQUAL( laterDocumentCalls->load(), 1 );
    BOOST_CHECK( !headBlobId( project.Root(), "p.kicad_pro" ).empty() );

    // Once the document is ready, an autosave runs every saver and commits
    *isReady = true;

    BOOST_CHECK(
            history.RunRegisteredSaversAndCommit( project.Root(), wxS( "Autosave" ), wxEmptyString, &isNotReady ) );
    history.WaitForPendingSave();

    BOOST_CHECK( !isNotReady );
    BOOST_CHECK_EQUAL( alwaysReadyCalls->load(), 2 );
    BOOST_CHECK_EQUAL( laterDocumentCalls->load(), 2 );
    BOOST_CHECK( !headBlobId( project.Root(), "p.kicad_pcb" ).empty() );

    history.UnregisterSaver( &alwaysReadyKey );
    history.UnregisterSaver( &documentKeys[0] );
    history.UnregisterSaver( &documentKeys[1] );
}


// Init opens or creates the repository once, and does so again when it has gone (#554)
BOOST_AUTO_TEST_CASE( InitCreatesTheRepositoryAgainOnceItHasGone )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    PROJECT_DIR            project( wxS( "kicad_qa_pieces_init_again" ) );

    LOCAL_HISTORY  history;
    const wxString gitDir = project.Path( wxS( ".history" ) ) + wxFileName::GetPathSeparator() + wxS( ".git" );

    BOOST_REQUIRE( history.Init( project.Root() ) );
    BOOST_REQUIRE( wxDirExists( gitDir ) );

    // The second call is the one every autosave makes
    BOOST_CHECK( history.Init( project.Root() ) );

    // What it remembers is that project's: a directory without a project is still no project
    const wxString notProject = project.Path( wxS( "not_a_project" ) );
    BOOST_REQUIRE( wxFileName::Mkdir( notProject ) );
    BOOST_CHECK( !history.Init( notProject ) );
    BOOST_CHECK( history.Init( project.Root() ) );

    // git writes its objects read-only, which the standard library's removal deletes on every platform
    std::error_code removeError;
    std::filesystem::remove_all( project.Path( wxS( ".history" ) ).ToStdWstring(), removeError );
    BOOST_REQUIRE_MESSAGE( !removeError, removeError.message() );
    BOOST_REQUIRE( !wxDirExists( gitDir ) );

    BOOST_CHECK( history.Init( project.Root() ) );
    BOOST_CHECK( wxDirExists( gitDir ) );
    BOOST_CHECK( history.CommitFullProjectSnapshot( project.Root(), wxS( "After" ) ) );
}


// A piece whose text the pool thread waits for until the test opens the gate, holding the save's task in flight. It
// says when the task first reaches the gate, which is after the task has created and opened the repository and before
// it commits.
class GATED_DEFERRED_TEXT : public HISTORY_DEFERRED_TEXT
{
public:
    GATED_DEFERRED_TEXT( std::string aText, std::shared_future<void> aGate, std::function<void()> aOnReachingGate ) :
            m_text( std::move( aText ) ),
            m_gate( std::move( aGate ) ),
            m_onReachingGate( std::move( aOnReachingGate ) )
    {
    }

    const std::string& Text() const override
    {
        m_onReachingGate();
        m_gate.wait();
        return m_text;
    }

private:
    std::string              m_text;
    std::shared_future<void> m_gate;
    std::function<void()>    m_onReachingGate;
};


// A project with no history yet, whose board's saver hands over a different gated text at every save
struct NEW_PROJECT_HISTORY
{
    NEW_PROJECT_HISTORY( const wxString& aName ) :
            m_project( aName ),
            m_gate( m_open.get_future().share() ),
            m_atGate( m_reached.get_future().share() )
    {
        m_history.RegisterSaver( &m_key,
                                 [this]( const wxString&, std::vector<HISTORY_FILE_DATA>& aFileData, bool )
                                 {
                                     HISTORY_FILE_DATA entry;
                                     entry.relativePath = wxS( "p.kicad_pcb" );
                                     entry.pieces.emplace_back( std::make_shared<const GATED_DEFERRED_TEXT>(
                                             "(kicad_pcb (save " + std::to_string( ++m_saves ) + "))\n", m_gate,
                                             [this]()
                                             {
                                                 if( !m_hasReached.exchange( true ) )
                                                     m_reached.set_value();
                                             } ) );
                                     aFileData.push_back( std::move( entry ) );
                                     return HISTORY_SAVER_RESULT::Produced;
                                 } );
    }

    ~NEW_PROJECT_HISTORY()
    {
        OpenGate();
        m_history.WaitForPendingSave();
        m_history.UnregisterSaver( &m_key );
    }

    void OpenGate()
    {
        if( !m_isOpen.exchange( true ) )
            m_open.set_value();
    }

    /// Wait until the first save's task is held at the gate: the repository is made and open, its commit not yet in
    void WaitUntilTheSaveIsAtTheGate() { m_atGate.wait(); }

    /// Open the gate from another thread after a while, for a caller that waits for the save in flight
    std::thread OpenGateLater()
    {
        return std::thread(
                [this]()
                {
                    std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
                    OpenGate();
                } );
    }

    PROJECT_DIR              m_project;
    LOCAL_HISTORY            m_history;
    std::promise<void>       m_open;
    std::shared_future<void> m_gate;
    std::atomic<bool>        m_isOpen{ false };
    std::promise<void>       m_reached;
    std::shared_future<void> m_atGate;
    std::atomic<bool>        m_hasReached{ false };
    std::atomic<int>         m_saves{ 0 };
    int                      m_key = 0;
};


// The first save of a project creates its repository in the save's pool task.  A read of the history asked for while
// that task is in flight waits for it, and so finds the first commit, not a repository still being made (#554). The
// read is asked for once the task has opened the new repository and is held before its commit: a read in that window
// once found no commit, when the task got there before the read (#678).
BOOST_AUTO_TEST_CASE( AReadBeforeTheFirstCommitLandsWaitsForIt )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    NEW_PROJECT_HISTORY    fixture( wxS( "kicad_qa_pieces_first_read" ) );

    const wxString root = fixture.m_project.Root();
    BOOST_REQUIRE( !fixture.m_history.HistoryExists( root ) );

    BOOST_REQUIRE( fixture.m_history.RunRegisteredSaversAndCommit( root, wxS( "Autosave" ), wxEmptyString ) );

    fixture.WaitUntilTheSaveIsAtTheGate();
    std::thread opener = fixture.OpenGateLater();

    // Asked while the commit waits at the gate
    const std::vector<LOCAL_HISTORY_SNAPSHOT_INFO> snapshots = fixture.m_history.GetSnapshots( root );
    opener.join();

    BOOST_REQUIRE_EQUAL( snapshots.size(), 1u );
    BOOST_CHECK( fixture.m_history.RestoreCommit( root, snapshots.front().hash, nullptr, false ) );
    BOOST_CHECK_EQUAL( readFile( fixture.m_project.Path( wxS( "p.kicad_pcb" ) ) ), "(kicad_pcb (save 1))\n" );
}


// Two saves in a row on a project with no history: an autosave whose task creates the repository and is still in
// flight, then an explicit save, which waits for it.  Both commits land, and what Init remembers is right (#554)
BOOST_AUTO_TEST_CASE( TwoSavesInARowOnANewProject )
{
    LIBGIT2_SCOPE          libgit;
    SCOPED_BACKUP_SETTINGS backup( BACKUP_FORMAT::INCREMENTAL );
    NEW_PROJECT_HISTORY    fixture( wxS( "kicad_qa_pieces_two_saves" ) );

    const wxString root = fixture.m_project.Root();

    BOOST_REQUIRE( fixture.m_history.RunRegisteredSaversAndCommit( root, wxS( "Autosave" ), wxEmptyString ) );

    // A second autosave while the first is in flight is dropped, as ever
    BOOST_CHECK( !fixture.m_history.RunRegisteredSaversAndCommit( root, wxS( "Autosave" ), wxEmptyString ) );

    std::thread opener = fixture.OpenGateLater();
    BOOST_CHECK( fixture.m_history.RunRegisteredSaversAndCommit( root, wxS( "PCB Save" ), wxS( "pcb" ) ) );
    opener.join();

    BOOST_CHECK_EQUAL( fixture.m_history.GetSnapshots( root ).size(), 2u );

    const std::string expected = "(kicad_pcb (save 2))\n";
    git_oid           expectedId;
    BOOST_REQUIRE( git_odb_hash( &expectedId, expected.data(), expected.size(), GIT_OBJECT_BLOB ) == 0 );
    BOOST_CHECK_EQUAL( headBlobId( root, "p.kicad_pcb" ), std::string( git_oid_tostr_s( &expectedId ) ) );

    // Init remembers the repository the pool task made, and the next save commits to it
    BOOST_CHECK( fixture.m_history.Init( root ) );
    BOOST_CHECK( fixture.m_history.RunRegisteredSaversAndCommit( root, wxS( "Autosave" ), wxEmptyString ) );
    fixture.m_history.WaitForPendingSave();
    BOOST_CHECK_EQUAL( fixture.m_history.GetSnapshots( root ).size(), 3u );
}


BOOST_AUTO_TEST_SUITE_END()
