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

#pragma once

#include <kicommon.h>
#include <io/kicad/kicad_io_utils.h>
#include <settings/common_settings.h>

#include <atomic>
#include <future>
#include <memory>
#include <vector>
#include <set>
#include <map>
#include <mutex>
#include <functional>
#include <cstdint>
#include <optional>
#include <string>
#include <wx/arrstr.h>
#include <wx/datetime.h>
#include <wx/string.h>
#include <wx/window.h>

class PROGRESS_REPORTER;
class PROJECT;

enum class SNAPSHOT_COMMIT_RESULT
{
    Error,
    NoChanges,
    Skipped, ///< Nothing was stored or compared with a snapshot, so the history's health is still unknown
    Committed
};


/**
 * Text that is produced on demand, by the thread that joins a file's pieces rather than by the thread that handed
 * them over.  An implementation may format on the first call and keep the result, so it must be safe to call from one
 * thread while the thread that made it goes on; the pool thread is the only caller.
 */
class KICOMMON_API HISTORY_DEFERRED_TEXT
{
public:
    virtual ~HISTORY_DEFERRED_TEXT() = default;

    /// The text of this piece.  May block while it is formatted; the reference stays valid as long as the object.
    virtual const std::string& Text() const = 0;
};


/**
 * One immutable piece of a file's text: text that already exists (shared, so handing it over copies no bytes), or
 * text that the pool thread asks for when it joins the pieces.  Set exactly one of the two members.
 */
struct KICOMMON_API HISTORY_PIECE
{
    HISTORY_PIECE() = default;
    HISTORY_PIECE( std::shared_ptr<const std::string> aText ) :
            text( std::move( aText ) )
    {
    }
    HISTORY_PIECE( std::shared_ptr<const HISTORY_DEFERRED_TEXT> aDeferred ) :
            deferred( std::move( aDeferred ) )
    {
    }

    std::shared_ptr<const std::string>           text;
    std::shared_ptr<const HISTORY_DEFERRED_TEXT> deferred;

    /// The piece's text, asking the deferred source for it when there is one.
    const std::string& Get() const;
};


/**
 * Data produced by a registered saver on the UI thread, consumed by either the background
 * local-history commit thread or the foreground autosave-file writer.  Each entry represents
 * one file to write.  The dispatcher joins @\p relativePath to a destination root chosen by
 * the active backup format and location preferences.
 *
 * A file's bytes come from one of three sources, tried in this order: @\p pieces, @\p content, @\p sourcePath.
 */
struct KICOMMON_API HISTORY_FILE_DATA
{
    wxString                   relativePath; ///< Destination path relative to the project root
    std::string                content;      ///< Serialized content (mutually exclusive with sourcePath)
    std::vector<HISTORY_PIECE> pieces;       ///< The file as pieces, joined in order by the background task
    wxString                   sourcePath;   ///< For file-copy savers (small files like .kicad_pro)
    /// Prettified, and in text mode's line endings: the bytes a board or a schematic save writes
    bool                      prettify = false;
    KICAD_FORMAT::FORMAT_MODE formatMode = KICAD_FORMAT::FORMAT_MODE::NORMAL;
    bool                      removed = false; ///< The file no longer exists and leaves the snapshot

    /**
     * Called on the pool thread once the entry is kept: committed (or found already in the history), or written as an
     * autosave file.  Never called for a cycle that was dropped (another saver was not ready, or nothing was left to
     * save) or a commit or write that failed, so a saver that counts only stored hand-overs offers a lost one again.
     */
    std::function<void()> onStored;
};


/**
 * A saver's last hand-over of a document and whether the history has stored it.  A hand-over is not a commit: the
 * cycle may be dropped after the saver ran (another saver was not ready), or the commit may fail after the text was
 * joined.  So a saver may answer HISTORY_SAVER_RESULT::NothingToSave only for a document unchanged since a hand-over
 * the history stored; any other is offered again.
 */
class KICOMMON_API HISTORY_HAND_OVER
{
public:
    /// Record \a aEntry as the hand-over of the document at \a aChangeCount: it counts once the history stores it.
    void Record( HISTORY_FILE_DATA& aEntry, uint64_t aChangeCount );

    /// The document at \a aChangeCount was handed over and the history stored it: there is nothing to save.
    bool IsStored( uint64_t aChangeCount ) const;

private:
    std::optional<uint64_t>            m_changeCount;
    std::shared_ptr<std::atomic<bool>> m_isStored;
};


/// What a saver answers when it is asked for its files.
enum class HISTORY_SAVER_RESULT
{
    Produced,      ///< Entries were appended
    NothingToSave, ///< The document is unchanged since it was last stored (HISTORY_FILE_DATA::onStored): nothing is
                   ///< appended
    NotReady       ///< The document cannot be handed over yet: an autosave commits nothing this cycle and retries
};


/**
 * A saver appends the files of its document to the list and answers one of #HISTORY_SAVER_RESULT.  When
 * @\p aMustComplete is true (an explicit save) it may not answer NotReady: it finishes whatever work is owed first.
 */
using HISTORY_SAVER = std::function<HISTORY_SAVER_RESULT( const wxString&, std::vector<HISTORY_FILE_DATA>&, bool )>;

struct KICOMMON_API LOCAL_HISTORY_SNAPSHOT_INFO
{
    wxString      hash;
    wxDateTime    date;
    wxString      summary;
    wxString      message;
    int           filesChanged = 0;
    wxArrayString changedFiles;
};

/**
 * Simple local history manager built on libgit2.  Stores history for project files in
 * a hidden .history git repository within the project directory.
 */
class KICOMMON_API LOCAL_HISTORY
{
public:
    LOCAL_HISTORY();
    ~LOCAL_HISTORY();

    /** Initialize the local history repository for the given project path.  Once a history directory has been
     *  opened or created, a later call for it checks only that its .git directory is still there: every autosave
     *  calls this, and opening the repository costs file-system work on the interface thread. */
    bool Init( const wxString& aProjectPath );

    /** Commit the given files to the local history repository. */
    bool CommitSnapshot( const std::vector<wxString>& aFiles, const wxString& aTitle );

    /**
     * Commit a snapshot of the entire project directory (excluding the .history directory and
     * ignored transient files) to the local history repository.  This does not modify any
     * document dirty flags; it purely mirrors on-disk state for history purposes.
     */
    bool CommitFullProjectSnapshot( const wxString& aProjectPath, const wxString& aTitle );

    /** Register a saver callback invoked during autosave history commits.
     *  The callback receives the project path and should populate aFileData with
     *  serialized content, pieces or source paths for inclusion, and answers whether it did
     *  (#HISTORY_SAVER_RESULT).
     *  @param aSaverObject Unique object pointer identifier for this saver (to prevent duplicate registration)
     *  @param aSaver The saver callback function
     *  @param aLifetime Optional liveness token owned by the serialized document.  When supplied,
     *         an expired token makes the saver-runner skip and drop the saver instead of invoking a
     *         callback that would dereference a freed document.  The autosave timer is shared across
     *         editor frames, so a saver can outlive the document it captures unless its lifetime is
     *         tracked here.
     *  @param aIsAlwaysReady True for a saver that never answers HISTORY_SAVER_RESULT::NotReady (the project's
     *         own files).  Such savers run after every other, so a document that is not ready ends an autosave
     *         round before they do their work. */
    void RegisterSaver( const void* aSaverObject, const HISTORY_SAVER& aSaver,
                        const std::weak_ptr<void>& aLifetime = {}, bool aIsAlwaysReady = false );

    /** Register \a aProject's own files (project, rules and library tables) for history snapshots.
     *  Every editor may call this; the project is registered once. */
    void RegisterProjectSaver( PROJECT* aProject );

    /** Unregister a previously registered saver callback.
     *  @param aSaverObject The object pointer that was used to register the saver */
    void UnregisterSaver( const void* aSaverObject );

    /** Clear all registered savers. */
    void ClearAllSavers();

    /** Run all registered savers and, if any staged changes differ from HEAD, create a commit.
     *  When @p aTagFileType is non-empty the new commit is tagged Save_<type>_N (manual save);
     *  empty leaves the commit untagged (autosave).
     *
     *  A tagged save is explicit: its savers are asked to complete (never answer NotReady).  An autosave in
     *  which any saver answers NotReady commits nothing, returns false and sets @p aIsNotReady, so the caller
     *  can retry soon.  When every saver answers NothingToSave nothing is handed to the background task.
     *  @param aIsNotReady Optional; set to whether a saver answered NotReady. */
    bool RunRegisteredSaversAndCommit( const wxString& aProjectPath, const wxString& aTitle,
                                       const wxString& aTagFileType = wxEmptyString, bool* aIsNotReady = nullptr );

    /**
     * Run all registered savers and write their output to autosave files instead of
     * committing to the local history repository.  Used when BACKUP_FORMAT::ZIP is
     * selected so the user still has crash recovery without a git store.
     *
     * Output location follows BACKUP_LOCATION:
     *   PROJECT_DIR  ->  "<projectpath>/<reldir>/_autosave-<basename>"
     *   USER_DIR     ->  "<user_root>/<reldir>/<basename>" (mirroring the project tree)
     *
     * Files are written via KIPLATFORM::IO::AtomicWriteFile so a crash mid-write
     * cannot leave a half-written autosave on disk.
     *
     * The savers run on the calling thread; joining, prettifying and writing run on one pool task, the one that
     * orders commits too.  An autosave that finds one still running skips its cycle.  Returns whether a task was
     * started (use #WaitForPendingSave before reading the files).  A saver's NotReady starts nothing and sets
     * @p aIsNotReady.
     */
    bool RunRegisteredSaversAsAutosaveFiles( const wxString& aProjectPath, bool* aIsNotReady = nullptr );

    /**
     * Enumerate autosave files newer than their corresponding source files for the
     * project at @p aProjectPath, restricted to sources whose extension is in
     * @p aExtensions.  Used by editors at startup to detect crash-recovery
     * candidates for files they own.
     *
     * Each entry in the returned vector has:
     *   first  - autosave file path
     *   second - corresponding source path under the project directory
     */
    std::vector<std::pair<wxString, wxString>> FindStaleAutosaveFiles( const wxString&              aProjectPath,
                                                                       const std::vector<wxString>& aExtensions ) const;

    /**
     * Resolve the autosaves a document load must offer for recovery.  A revert discards the
     * edits the autosaves hold, so the autosaves of @p aExtensions are removed and nothing is
     * returned; any other load returns FindStaleAutosaveFiles().
     */
    std::vector<std::pair<wxString, wxString>> ResolveAutosavesForLoad( const wxString&              aProjectPath,
                                                                        const std::vector<wxString>& aExtensions,
                                                                        bool                         aReverting ) const;

    /**
     * Enumerate every (autosave, source) pair found under @p aAutosaveRoot for the project
     * at @p aProjectPath, honoring @p aLocation for name resolution.  The walk terminates on
     * symlink cycles and refuses to follow links out of @p aAutosaveRoot, so a project
     * directory that contains a root-escape symlink (e.g. a Wine prefix's dosdevices/z: -> /)
     * cannot send it walking the whole filesystem.  Exposed as a static entry point so the
     * traversal can be exercised without the settings singleton.
     *
     * Each entry has:
     *   first  - autosave file path
     *   second - corresponding source path under the project directory
     */
    static std::vector<std::pair<wxString, wxString>>
    CollectAutosaveFilePairs( const wxString& aAutosaveRoot, const wxString& aProjectPath, BACKUP_LOCATION aLocation );

    /**
     * Delete a file of the history repository, such as a superseded pack or a pruned loose object.
     *
     * Git writes those files read-only, and Windows refuses to delete a read-only file, so the
     * attribute is cleared first.  A failure is traced and never shown: wxRemoveFile's own error
     * report is a modal box on the interface thread.
     *
     * @return true when @p aPath no longer exists.
     */
    static bool RemoveHistoryFile( const wxString& aPath );

    /**
     * Remove every autosave file under the project at @p aProjectPath regardless of
     * which source it shadowed.  Used by the project manager to sweep autosaves on
     * project close so nothing is left to prompt on next launch.  Manual-save callers
     * should prefer the source-scoped overload below to avoid wiping autosaves for
     * files this save did not actually persist.
     */
    void RemoveAutosaveFiles( const wxString& aProjectPath ) const;

    /**
     * Remove only the autosave files corresponding to @p aSourcePaths.  Called after a
     * successful manual save so we drop autosaves the save just superseded without
     * touching unsaved siblings (e.g. a PCB save must not erase a dirty schematic
     * sheet's autosave when both editors are open).
     */
    void RemoveAutosaveFiles( const wxString& aProjectPath, const std::vector<wxString>& aSourcePaths ) const;

    /** Record that a file has been modified and should be included in the next snapshot. */
    void NoteFileChange( const wxString& aFile );

    /** Commit any pending modified files to the history repository. */
    bool CommitPending();

    /** Return true if history exists for the project. */
    bool HistoryExists( const wxString& aProjectPath );

    /** Tag a manual save in the local history repository. */
    bool TagSave( const wxString& aProjectPath, const wxString& aFileType );

    /** Create a new commit duplicating the tree pointed to by Last_Save_<fileType> and move the
     *  Last_Save_<fileType> tag to the new commit (used when user discards changes). */
    bool CommitDuplicateOfLastSave( const wxString& aProjectPath, const wxString& aFileType, const wxString& aMessage );

    /** Enforce total size limit by rebuilding trimmed history keeping newest commits whose
     *  cumulative unique blob sizes fit within limit. */
    bool EnforceSizeLimit( const wxString& aProjectPath, size_t aMaxBytes, PROGRESS_REPORTER* aReporter = nullptr );

    /** Return true if the autosave data is newer than the last manual save. */
    bool HeadNewerThanLastSave( const wxString& aProjectPath );

    /** Return the current head commit hash. */
    wxString GetHeadHash( const wxString& aProjectPath );

    /** Restore the project files to the state recorded by the given commit hash.  When aConfirm
     *  is true a yes/no prompt is shown before any file is overwritten, callers that have already
     *  asked the user (the startup recovery prompt) pass false to avoid a double prompt. */
    bool RestoreCommit( const wxString& aProjectPath, const wxString& aHash, wxWindow* aParent = nullptr,
                        bool aConfirm = true );

    /** Snapshots (commits) for the project, newest first. */
    std::vector<LOCAL_HISTORY_SNAPSHOT_INFO> GetSnapshots( const wxString& aProjectPath );

    /** Write files recorded at aHash into aDestDir, recreating the project's
     *  relative folder structure. Used to reconstruct a multi-file document (e.g.
     *  a schematic hierarchy) at a commit. When aExtensions is non-empty only
     *  files ending in one of them are written, so a compare can skip large
     *  unrelated files (3D models, gerbers, the other editor's document). */
    bool ExtractAllFilesAtCommit( const wxString& aProjectPath, const wxString& aHash, const wxString& aDestDir,
                                  const std::vector<wxString>& aExtensions = {} );

    /** Fingerprint of all files ending in aExtension recorded by commit aHash
     *  (sorted path:blob pairs). Empty when the commit has no such file. Two
     *  commits with equal fingerprints hold identical content for that type, so
     *  callers can collapse consecutive duplicates into one revision. */
    wxString TreeFingerprint( const wxString& aProjectPath, const wxString& aHash, const wxString& aExtension );

    /** Show a dialog allowing the user to choose a snapshot to restore. */
    void ShowRestoreDialog( const wxString& aProjectPath, wxWindow* aParent );

    /** Block until any pending background save completes.  Call before reading repo
     *  state (HeadNewerThanLastSave / GetHeadHash) at close time so an in-flight
     *  autosave can't leave the close path with a stale view of HEAD. */
    void WaitForPendingSave();

    /** True while a background compaction started by autosave is still running. */
    bool IsCompacting() const;

    /** Run EnforceSizeLimit without a reporter on a background thread, after any running
     *  compaction.  Compaction only packs, so it never trims history down to the limit. */
    void EnforceSizeLimitInBackground( const wxString& aProjectPath, size_t aMaxBytes );

private:
    std::vector<LOCAL_HISTORY_SNAPSHOT_INFO> LoadSnapshots( const wxString& aProjectPath );

    /** EnforceSizeLimit with the history directory already resolved, so it can run off the UI thread. */
    bool enforceSizeLimit( const wxString& aProjectPath, const wxString& aHistoryPath, size_t aMaxBytes,
                           PROGRESS_REPORTER* aReporter );

    /** Execute file writes and git commit on a background thread. */
    SNAPSHOT_COMMIT_RESULT commitInBackground( const wxString& aProjectPath, const wxString& aTitle,
                                               const std::vector<HISTORY_FILE_DATA>& aFileData, bool aIsManualSave,
                                               wxString& aError );

    /** Start packing loose history objects on a background thread once they exceed @p aLooseLimit
     *  bytes, so the close-time size check rarely finds anything to do. */
    void scheduleCompaction( const wxString& aProjectPath, size_t aLooseLimit );

    /** Ask every saver for its files on the calling thread: the savers that may not be ready (the documents) in the
     *  order they registered, then the always-ready ones.  The entries of a saver that answers
     *  NothingToSave are dropped.  A NotReady answer to an autosave ends the round and returns false, with no
     *  entries kept: the cycle commits nothing.  An explicit save may not be answered NotReady, so that answer is
     *  logged and the saver counts as having nothing. */
    bool collectSaverFiles( const wxString& aProjectPath, bool aMustComplete,
                            std::vector<HISTORY_FILE_DATA>& aFileData );

    /** Drop tracked savers whose owning document has been freed, before any saver runs. */
    void pruneExpiredSavers();

    // A registered saver plus the optional liveness token of the document it serializes.  Tracking
    // is opt-in because a live token at registration is what distinguishes a tracked saver from an
    // untracked one (a default-constructed weak_ptr is indistinguishable from an expired one).
    struct SAVER_ENTRY
    {
        const void*         object = nullptr;
        HISTORY_SAVER       saver;
        std::weak_ptr<void> lifetime;
        bool                tracked = false;
        bool                isAlwaysReady = false;
    };

    std::vector<SAVER_ENTRY>::iterator findSaver( const void* aSaverObject );

    std::set<wxString>       m_pendingFiles;
    std::vector<SAVER_ENTRY> m_savers; ///< In registration order, never in the order of their addresses

    /// #Init opened or created the history of @a aProjectPath at @a aHistoryPath, and its .git directory is still there
    bool isInitialized( const wxString& aProjectPath, const wxString& aHistoryPath );

    /// For a read of the history: wait for a save in flight that creates the repository, since that save's task opens
    /// the new repository before its first commit lands, and a read in between would find no commit
    void waitForFirstCommit();

    /// The project directory and history directory #Init last opened or created a repository for, so a later call
    /// for them need neither scan the project directory nor open the repository again
    wxString   m_initializedProject;
    wxString   m_initializedHistory;
    std::mutex m_initializedHistoryMutex;

    std::atomic<bool> m_saveInProgress{ false };
    std::atomic<bool> m_isFirstCommitInFlight{ false }; ///< the save in flight creates the repository
    std::future<bool> m_pendingFuture;

    std::atomic<bool> m_cancelCompaction{ false };
    std::future<void> m_compactFuture;
};
