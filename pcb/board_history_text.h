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

#ifndef BOARD_HISTORY_TEXT_H
#define BOARD_HISTORY_TEXT_H

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <io/kicad/kicad_io_utils.h>

#include <wx/string.h>

#include <board.h>

class EDA_ITEM;
class FOOTPRINT;
struct HISTORY_PIECE;
class NETINFO_ITEM;
class PCB_IO_KICAD_SEXPR;


/**
 * The text of a board's file kept up to date between saves, so that a local-history save need not format the whole
 * board.
 *
 * A board file is an opening, one text per top-level item in a fixed order, and a closing.  This keeps each top-level
 * item's text and the items' file order, and hears every change to the board as a listener: an item added, changed or
 * removed (a pad's change is its footprint's) is marked dirty and leaves the order, and catching up formats the dirty
 * items again and places them back, a slice at a time within a time budget.  The order is kept across edits, never
 * built again, since building it for a large board costs more than a frame.
 *
 * Joined, the opening, the item texts in order and the closing are byte for byte what
 * #PCB_IO_KICAD_SEXPR::FormatBoardToFormatter writes for the board at that moment.  What keeps the kept texts honest:
 * - the board's notices, which every commit, revert, undo, redo and zone fill sends;
 * - #OnBoardModified, which the editor calls at each modification: one that no item notice preceded empties the
 *   cache, since something changed that told no one;
 * - a check, at each modification, at each snapshot and (for the net names) at each slice, of the board state that
 *   item texts read but that sends no item notice: the opening (layers, stackup, setup), the net names and the
 *   board's embedded files.  A change empties the cache.
 * - a group's text and place in the order depend on its members, so a notice for a member marks its group dirty, both
 *   the group it is in now and the one it was in when that group was last formatted.
 *
 * The cache costs nothing until it is started, by the first modification.  Then every item is dirty and the first
 * catching up is a whole-board format, in slices.
 *
 * Items are formatted by one writer that lives as long as the cache, since an item's text reads the board the writer
 * last opened (copper layer count, group membership).
 *
 * A zone's text is mostly its fill outlines.  A dirty zone's slice formats the zone's opening and closing, which read
 * the live zone, and copies its fill outlines; the copy becomes a deferred piece, formatted once, by whoever first
 * joins a snapshot that holds it (the pool thread), by the static formatter function the whole-file path calls.  A
 * zone with no fill is formatted whole, as any other item.
 *
 * A footprint with many children (#SetFootprintPartsThreshold) is formatted in parts, over as many slices as it
 * needs: its opening, its children in file order, its closing, each step within the slice's budget.  A partly
 * formatted footprint starts again at any notice for it or for any of its children, at any modification, and at
 * #RestartPartialFootprint; and at each slice its lists of children are compared, pointer by pointer, with the lists
 * as they were at its opening, so a child added or removed with no notice starts it again too and no child that has
 * left it is reached.  It stays dirty until its closing is formatted, so no snapshot is taken from part of its text.
 *
 * Everything here but #TEXT_PIECE::Text and #SNAPSHOT::Join runs on the thread that owns the board.  A #SNAPSHOT holds
 * only immutable shared pieces and copies, so it may be joined on any thread while the board goes on changing, the
 * zones it holds refilled or deleted.
 */
class BOARD_HISTORY_TEXT : public BOARD_LISTENER
{
public:
    /**
     * One immutable piece of the file's text.  Most pieces are made with their text.  A deferred piece holds what is
     * needed to make it (a zone's copied fill outlines) and makes it the first time #Text is called, whichever thread
     * that is, exactly once; the maker is dropped then, and every later call, on any thread, returns the same string.
     * So a piece may be shared by successive snapshots and joined on a thread that the board knows nothing of.
     */
    class TEXT_PIECE
    {
    public:
        explicit TEXT_PIECE( std::string aText );

        /// A piece whose text is made by \a aMaker, which must read nothing that can change or go away.
        explicit TEXT_PIECE( std::function<std::string()> aMaker );

        TEXT_PIECE( const TEXT_PIECE& ) = delete;
        TEXT_PIECE& operator=( const TEXT_PIECE& ) = delete;

        /// The text; a deferred piece makes it now if it has not been made.  Safe to call from any thread.
        const std::string& Text() const;

        /// True for a piece made with a maker, whether or not it has run.
        bool IsDeferred() const { return m_isDeferred; }

        /// True when the text is there: a piece made with its text, or a deferred piece whose maker has run.
        bool IsMade() const { return m_isMade.load( std::memory_order_acquire ); }

    private:
        mutable std::string                  m_text;
        mutable std::function<std::string()> m_maker;
        mutable std::once_flag               m_once;
        mutable std::atomic<bool>            m_isMade;
        bool                                 m_isDeferred;
    };

    using PIECE = std::shared_ptr<const TEXT_PIECE>;

    /// The board's file at one moment, as pieces to join in order: the opening, the items' pieces, the closing.
    struct SNAPSHOT
    {
        PIECE m_opening;
        /// Every non-empty item text in file order; shared, as prepared, with the cache and other snapshots
        std::shared_ptr<const std::vector<PIECE>> m_itemPieces;
        PIECE                                     m_closing;
        uint64_t                                  m_changeCount = 0; ///< #GetChangeCount when the snapshot was taken

        /// Every piece in order, copied into one list.
        std::vector<PIECE> Pieces() const;

        /// The joined text.  Makes the deferred pieces not yet made, so the first call does their work; the one
        /// place to do that is a pool thread.  Safe to call from any thread, and from several at once.
        std::string Join() const;

        /// The bytes a save of the board writes: the joined text prettified in @a aMode, with text mode's line
        /// endings (CRLF on Windows).  The work of #Join and more, so for a pool thread too.
        std::string FileBytes( KICAD_FORMAT::FORMAT_MODE aMode ) const;

        /// How many of the pieces are deferred, whether or not they have been made.
        size_t DeferredCount() const;
    };

    /// \a aSnapshot as one piece for the local history, joined when the pool thread first asks for its text.
    static HISTORY_PIECE MakeHistoryPiece( SNAPSHOT aSnapshot );

    /// Why the whole cache was emptied, counted by #GetCounters.
    struct COUNTERS
    {
        uint64_t m_unannouncedModifications = 0; ///< a modification that no item notice preceded
        uint64_t m_boardStateChanges = 0;        ///< the opening, a net's name or the embedded files changed
        uint64_t m_unknownItems = 0;             ///< a notice for an item on the board that the cache never heard of
        uint64_t m_requested = 0;                ///< #InvalidateAll called from outside
        uint64_t m_scans = 0;                    ///< every item of the board listed again as dirty
        uint64_t m_itemsFormatted = 0;           ///< whole or in parts
        uint64_t m_slices = 0;
        uint64_t m_footprintSteps = 0;    ///< opening, children and closing of footprints in parts
        uint64_t m_footprintsInParts = 0; ///< footprints whose closing was formatted, of those in parts
        uint64_t m_footprintRestarts = 0; ///< a footprint partly formatted, thrown away to start again

        uint64_t WholeInvalidations() const
        {
            return m_unannouncedModifications + m_boardStateChanges + m_unknownItems + m_requested;
        }
    };

    /// Listen to \a aBoard, which must outlive this.  The cache starts empty and stopped.
    explicit BOARD_HISTORY_TEXT( BOARD& aBoard );

    ~BOARD_HISTORY_TEXT() override;

    BOARD_HISTORY_TEXT( const BOARD_HISTORY_TEXT& ) = delete;
    BOARD_HISTORY_TEXT& operator=( const BOARD_HISTORY_TEXT& ) = delete;

    /**
     * The board was modified (the editor's OnModify).  The first call starts the cache.  Later, a call that no item
     * notice preceded since the one before empties the cache, as does a change of the board state item texts read;
     * an item whose text resolves text variables through other items (an outline-font text's render cache) is
     * marked dirty at every call.
     */
    void OnBoardModified();

    /// Start keeping the text, if not started: every item of the board becomes dirty.
    void Start();

    /// Empty the cache: every item of the board becomes dirty again.  Does nothing before the cache is started.
    void InvalidateAll();

    /**
     * Whether a dirty zone's fill outlines are copied and left to be formatted by whoever first joins a snapshot
     * (true, the default) or formatted in the slice with the rest of the zone.  Off, it is what the cache did
     * before fills were deferred; the timing tool uses it to measure the difference.  Takes effect for items
     * formatted after the call.
     */
    void SetDefersZoneFills( bool aIsDeferred ) { m_isDeferringZoneFills = aIsDeferred; }

    bool IsDeferringZoneFills() const { return m_isDeferringZoneFills; }

    /**
     * The fewest children (pads, graphic items, points, zones, groups and constraints) for which a footprint is
     * formatted in parts over slices; one with fewer is formatted in one step.  SIZE_MAX formats every footprint
     * whole, as the cache did before footprints were split, and the timing tool uses it to measure the difference;
     * 0 splits every footprint, which the tests use.  Takes effect for footprints started after the call.
     */
    void SetFootprintPartsThreshold( size_t aChildCount ) { m_footprintPartsThreshold = aChildCount; }

    size_t GetFootprintPartsThreshold() const { return m_footprintPartsThreshold; }

    /// The children of \a aFootprint that #SetFootprintPartsThreshold counts.  Cheap: the sizes of its lists.
    static size_t CountFootprintChildren( const FOOTPRINT* aFootprint );

    /**
     * See #SetFootprintPartsThreshold.  On the largest demo board the slowest footprint with fewer children formats
     * in 0.4 to 0.6 ms, less than the largest single part of any footprint (0.7 to 1 ms) and the largest zone's
     * fill copy (1.4 ms), so formatting it whole adds no longer step to a slice; the timing tool prints the figures for
     * other thresholds.  A footprint that finishes in the slice it starts in costs the same either way.
     */
    static constexpr size_t DEFAULT_FOOTPRINT_PARTS_THRESHOLD = 32;

    /// True while a footprint is partly formatted: begun in an earlier slice, its closing not yet formatted.
    bool IsFootprintInProgress() const { return m_partialItem != nullptr && m_isPartialOpened; }

    /**
     * Throw away what a partly formatted footprint has of its text, so it starts again from its opening at the next
     * slice.  For a tool that begins to change items in place, which tells no one until its commit.
     */
    void RestartPartialFootprint();

    bool IsStarted() const { return m_isStarted; }

    /// Started, and nothing is dirty: a snapshot can be taken.
    bool IsCaughtUp() const { return m_isStarted && !m_isScanPending && m_dirtyCount == 0; }

    /// The number of dirty top-level items; while every item waits to be listed again this is not known, and is 0.
    size_t GetDirtyCount() const { return m_dirtyCount; }

    /// True when every item of the board waits to be listed again (just started, or emptied).
    bool IsEmptied() const { return m_isScanPending; }

    /// True when \a aItem, a top-level item, waits to be formatted.
    bool IsDirty( const BOARD_ITEM* aItem ) const;

    /// The dirty top-level items, in no particular order.
    std::vector<const BOARD_ITEM*> GetDirtyItems() const;

    /// The number of top-level items the cache knows.
    size_t GetItemCount() const { return m_entries.size(); }

    /**
     * Run one slice of catching up: list the board's items if the cache was emptied, then format dirty items, each
     * placed in the order at once, until \a aBudget has passed.  A slice does at least one step, so a zero budget
     * still makes progress.  Return true when caught up.
     */
    bool CatchUp( std::chrono::microseconds aBudget );

    /// An item a slice spent far longer on than the processor did (#998): the trace of the slices names it.
    struct SLOW_ITEM
    {
        wxString  m_class;           ///< the item's class name
        long long m_wallNs = 0;      ///< the time formatting it took
        long long m_processorNs = 0; ///< the interface thread's processor time for it
        int       m_fillPoints = 0;  ///< a zone's points in its fills, over its layers; 0 for anything else
    };

    /// An item whose wall time exceeds its processor time by more than this is kept as slow
    static constexpr std::chrono::milliseconds SLOW_ITEM_WAIT{ 20 };

    /**
     * Time each item CatchUp() formats by this clock of the calling thread's processor time, in nanoseconds, and keep
     * the slow ones (TakeSlowItems()). nullptr, the default, times nothing, so that a slice does no extra work while
     * nobody traces it.
     */
    void SetProcessorClock( long long ( *aClock )() ) { m_processorClock = aClock; }

    /// The slow items since the last call, which are then forgotten
    std::vector<SLOW_ITEM> TakeSlowItems() { return std::exchange( m_slowItems, {} ); }

    /// Catch up with no budget.
    void CatchUpFully();

    /**
     * The board's file as pieces, or nothing while the cache is not caught up.  The opening and closing are formatted
     * now from the board; if the board state item texts read has changed, the cache is emptied and nothing returned.
     */
    std::optional<SNAPSHOT> TakeSnapshot();

    /**
     * Prepare the list of the items' pieces a snapshot hands over, so #TakeSnapshot need not make it: one pass over
     * every item, milliseconds on a large board, for an idle slice rather than the save.  Only while caught up; the
     * list stays good until an item leaves or enters its place in the order.  Return true when it did the work.
     */
    bool PrepareSnapshot();

    /// Caught up, and the items' pieces prepared for the order as it is.
    bool IsSnapshotPrepared() const;

    /// #TakeSnapshot joined into one string.
    std::optional<std::string> GetText();

    /// Where a kept text first differs from another text of the board's file (#897).
    struct TEXT_DIFFERENCE
    {
        size_t      m_offset;    ///< the first byte that differs, or the shorter text's length
        size_t      m_keptSize;  ///< the kept text's size
        size_t      m_otherSize; ///< the other text's size
        std::string m_near;      ///< the other text around #m_offset, as #EscapedExcerpt makes it
    };

    /// How many bytes of the other text #TEXT_DIFFERENCE::m_near quotes, before and after the difference together.
    static constexpr size_t EXCERPT_BYTES = 80;

    /// Where \a aKept first differs from \a aOther; nothing when they are equal.
    static std::optional<TEXT_DIFFERENCE> FirstDifference( const std::string& aKept, const std::string& aOther );

    /**
     * Up to #EXCERPT_BYTES bytes of \a aText centered on \a aOffset, on one line of printable ASCII: a backslash and
     * a quote are escaped with a backslash, and so is every other byte outside ' ' to '~' (a line break, a tab, a byte
     * of a UTF-8 character): a backslash then n, t, or x and two hexadecimal digits.
     */
    static std::string EscapedExcerpt( const std::string& aText, size_t aOffset );

    /**
     * Compare the kept text with a whole-file format of the board now, made by a writer of its own: where they first
     * differ, or nothing when they are equal or when there is no text to compare (not caught up, or the board state
     * changed and the cache was emptied).  For the check mode of the UI suite (#897); it formats the whole board.
     */
    std::optional<TEXT_DIFFERENCE> CompareWithWholeFormat();

    /// Counts every change the cache heard and every time it was emptied; a snapshot records it.
    uint64_t GetChangeCount() const { return m_changeCount; }

    const COUNTERS& GetCounters() const { return m_counters; }

    void OnBoardItemAdded( BOARD& aBoard, BOARD_ITEM* aBoardItem ) override;
    void OnBoardItemsAdded( BOARD& aBoard, std::vector<BOARD_ITEM*>& aBoardItems ) override;
    void OnBoardItemRemoved( BOARD& aBoard, BOARD_ITEM* aBoardItem ) override;
    void OnBoardItemsRemoved( BOARD& aBoard, std::vector<BOARD_ITEM*>& aBoardItems ) override;
    void OnBoardItemChanged( BOARD& aBoard, BOARD_ITEM* aBoardItem ) override;
    void OnBoardItemsChanged( BOARD& aBoard, std::vector<BOARD_ITEM*>& aBoardItems ) override;
    void OnBoardNetSettingsChanged( BOARD& aBoard ) override;
    void OnBoardCompositeUpdate( BOARD& aBoard, std::vector<BOARD_ITEM*>& aAddedItems,
                                 std::vector<BOARD_ITEM*>& aRemovedItems,
                                 std::vector<BOARD_ITEM*>& aChangedItems ) override;

private:
    struct ENTRY;

    /// The file order within one section, over entries.
    struct ENTRY_ORDER
    {
        int m_section;

        bool operator()( const ENTRY* aFirst, const ENTRY* aSecond ) const;
    };

    using SECTION = std::set<ENTRY*, ENTRY_ORDER>;

    /// What the cache keeps for one top-level item.
    struct ENTRY
    {
        BOARD_ITEM*        m_item = nullptr;
        int                m_section = 0;
        std::vector<PIECE> m_pieces;             ///< the item's text in order; a zone's fills are one deferred piece
        SECTION::iterator  m_position;           ///< valid while placed
        bool               m_isPlaced = false;   ///< in its section's order
        bool               m_isDirty = false;    ///< waits to be formatted
        bool               m_isVolatile = false; ///< its text resolves text variables through other items

        /// For a group or generator, its members when it was last formatted.
        std::vector<const EDA_ITEM*> m_members;
    };

    /// What item texts read from the board without an item notice when it changes.
    struct BOARD_STATE
    {
        std::string                                       m_opening;
        std::unordered_map<const NETINFO_ITEM*, wxString> m_netNames;
        std::string                                       m_embeddedFiles;
    };

    enum class REASON
    {
        UNANNOUNCED_MODIFICATION,
        BOARD_STATE,
        UNKNOWN_ITEM,
        REQUESTED
    };

    void invalidate( REASON aReason );
    void clear();
    void scan();

    void noteAddedOrChanged( BOARD_ITEM* aItem, bool aIsAdded );
    void noteRemoved( BOARD_ITEM* aItem );

    /// The item, or the footprint or table it belongs to, whose parent is the board; null if not on the board.
    BOARD_ITEM* topLevelOf( BOARD_ITEM* aItem ) const;

    ENTRY& addEntry( BOARD_ITEM* aItem, int aSection );
    void   markDirty( ENTRY& aEntry );
    void   markDirtyByAddress( const EDA_ITEM* aItem );
    void   eraseEntry( std::unordered_map<const BOARD_ITEM*, ENTRY>::iterator aPosition );

    /// Mark dirty the groups \a aItem was in at their last format and, if \a aIsAlive, the groups it is in now.
    void markGroupsDirty( BOARD_ITEM* aItem, bool aIsAlive );
    void recordMembers( ENTRY& aGroupEntry );
    void forgetMembers( ENTRY& aGroupEntry );

    void formatAndPlace( ENTRY& aEntry );

    /// True if \a aEntry is a footprint to be formatted in parts: it has begun, or has enough children.
    bool isFormattedInParts( const ENTRY& aEntry ) const;

    /**
     * Take steps on a footprint formatted in parts, at least one, until it is whole or \a aBudget has passed since
     * \a aStart.  Return true if it is whole (and placed in the order).
     */
    bool formatFootprintPart( ENTRY& aEntry, std::chrono::steady_clock::time_point aStart,
                              std::chrono::microseconds aBudget );

    /// The item's text is in its pieces: it is clean now, and goes into its section's order.
    void finishAndPlace( ENTRY& aEntry );

    /// Forget the progress of the footprint in parts, keeping which one it is.
    void resetPartialFootprint();

    /// The children of \a aFootprint as its own lists hold them, in no file order, into \a aMembers.
    static void listFootprintMembers( const FOOTPRINT* aFootprint, std::vector<const BOARD_ITEM*>& aMembers );

    /// Format the opening and read the net names and embedded files into \a aState.
    void        readBoardState( BOARD_STATE& aState );
    std::string readEmbeddedFiles() const;

    /// True if a net's name changed since the state was read; new nets are added to the state.
    bool haveNetNamesChanged();

    /// True if the board state changed since it was read; the state is read again either way.
    bool hasBoardStateChanged();

    /// The items' pieces, prepared or listed now (and kept as prepared).  Only while caught up.
    std::shared_ptr<const std::vector<PIECE>> itemPieces();

    BOARD&                              m_board;
    std::unique_ptr<PCB_IO_KICAD_SEXPR> m_writer;

    bool m_isStarted = false;
    bool m_isScanPending = false;
    bool m_isNoticeSinceModification = false;
    bool m_isDeferringZoneFills = true;

    size_t m_footprintPartsThreshold = DEFAULT_FOOTPRINT_PARTS_THRESHOLD;

    /// The footprint being formatted in parts, a dirty entry's key, or null: at most one at a time, taken first
    const BOARD_ITEM*  m_partialItem = nullptr;
    std::vector<PIECE> m_partialPieces; ///< its text so far, one piece per slice
    size_t             m_partialNextChild = 0;

    /// Its children in file order, sorted when its opening was formatted, and the footprint's own lists of them as
    /// they were then.  The order is used in a later slice only if the lists hold the same children in the same
    /// places, so no child that has left the footprint is reached.
    std::vector<const BOARD_ITEM*> m_partialChildren;
    std::vector<const BOARD_ITEM*> m_partialMembers;
    std::vector<const BOARD_ITEM*> m_membersNow; ///< reused, to compare with m_partialMembers
    bool                           m_isPartialOpened = false;

    std::unordered_map<const BOARD_ITEM*, ENTRY> m_entries;
    std::vector<SECTION>                         m_sections;

    /// Items waiting to be formatted.  Entries are checked when taken, so one may be listed after it is gone.
    std::deque<const BOARD_ITEM*> m_dirtyQueue;
    size_t                        m_dirtyCount = 0;

    /// Each member of a group, as of that group's last format, to its group.
    std::unordered_map<const EDA_ITEM*, const BOARD_ITEM*> m_groupOfMember;

    std::unordered_set<const BOARD_ITEM*> m_volatileItems;

    BOARD_STATE m_boardState;
    uint64_t    m_changeCount = 0;
    COUNTERS    m_counters;

    /// Keep \a aItem as slow if formatting it, from \a aStart and \a aProcessorStart, waited over SLOW_ITEM_WAIT
    void keepIfSlow( const BOARD_ITEM* aItem, std::chrono::steady_clock::time_point aStart, long long aProcessorStart );

    long long ( *m_processorClock )() = nullptr; ///< SetProcessorClock()
    std::vector<SLOW_ITEM> m_slowItems;          ///< TakeSlowItems()

    /// Moves whenever an item enters or leaves its place in a section, the only ways the items' pieces change
    uint64_t m_placementCount = 0;

    /// The items' pieces as #PrepareSnapshot or #TakeSnapshot last listed them, at #m_preparedPlacementCount
    std::shared_ptr<const std::vector<PIECE>> m_preparedItemPieces;
    uint64_t                                  m_preparedPlacementCount = 0;

    /// The footprints in file order, which the closing reads: listed with #m_preparedItemPieces, and good as long as
    /// that is
    std::vector<const BOARD_ITEM*> m_preparedFootprints;
};

#endif // BOARD_HISTORY_TEXT_H
