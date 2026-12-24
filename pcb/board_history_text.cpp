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

#include <board_history_text.h>

#include <algorithm>

#include <wx/debug.h>
#include <wx/log.h>

#include <constraints/pcb_constraint.h>
#include <embedded_files.h>
#include <footprint.h>
#include <local_history.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_generator.h>
#include <pcb_group.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_point.h>
#include <pcb_track.h>
#include <richio.h>
#include <zone.h>


namespace
{

/// wxLogTrace mask for the cache's invalidations and scans.
const wxChar* const traceBoardHistoryText = wxT( "KICAD_BOARD_HISTORY_TEXT" );

using FILE_SECTION = PCB_IO_KICAD_SEXPR::BOARD_FILE_SECTION;

/// A group, or a generator (which is a group), whose members the cache tracks.
bool isGroup( const BOARD_ITEM* aItem )
{
    return aItem->Type() == PCB_GROUP_T || aItem->Type() == PCB_GENERATOR_T;
}

} // namespace


BOARD_HISTORY_TEXT::TEXT_PIECE::TEXT_PIECE( std::string aText ) :
        m_text( std::move( aText ) ),
        m_isMade( true ),
        m_isDeferred( false )
{
}


BOARD_HISTORY_TEXT::TEXT_PIECE::TEXT_PIECE( std::function<std::string()> aMaker ) :
        m_maker( std::move( aMaker ) ),
        m_isMade( false ),
        m_isDeferred( true )
{
}


const std::string& BOARD_HISTORY_TEXT::TEXT_PIECE::Text() const
{
    if( m_isDeferred )
    {
        std::call_once( m_once,
                        [this]()
                        {
                            m_text = m_maker();
                            m_maker = nullptr; // frees what the maker held, the copied outlines
                            m_isMade.store( true, std::memory_order_release );
                        } );
    }

    return m_text;
}


std::vector<BOARD_HISTORY_TEXT::PIECE> BOARD_HISTORY_TEXT::SNAPSHOT::Pieces() const
{
    std::vector<PIECE> pieces;
    pieces.reserve( ( m_itemPieces ? m_itemPieces->size() : 0 ) + 2 );
    pieces.push_back( m_opening );

    if( m_itemPieces )
        pieces.insert( pieces.end(), m_itemPieces->begin(), m_itemPieces->end() );

    pieces.push_back( m_closing );
    return pieces;
}


std::string BOARD_HISTORY_TEXT::SNAPSHOT::Join() const
{
    static const std::vector<PIECE> noPieces;
    const std::vector<PIECE>&       itemPieces = m_itemPieces ? *m_itemPieces : noPieces;

    size_t size = m_opening->Text().size() + m_closing->Text().size();

    for( const PIECE& piece : itemPieces )
        size += piece->Text().size();

    std::string text;
    text.reserve( size );
    text += m_opening->Text();

    for( const PIECE& piece : itemPieces )
        text += piece->Text();

    text += m_closing->Text();
    return text;
}


std::string BOARD_HISTORY_TEXT::SNAPSHOT::FileBytes( KICAD_FORMAT::FORMAT_MODE aMode ) const
{
    std::string text = Join();

    // As PRETTIFIED_FILE_OUTPUTFORMATTER writes the file: laid out, then in text mode, CRLF on Windows (#611, #615)
    KICAD_FORMAT::Prettify( text, aMode );
    KICAD_FORMAT::ToTextModeLineEndings( text );

    return text;
}


namespace
{
/// A snapshot handed to the local history, joined by the pool thread when it asks.
class SNAPSHOT_HISTORY_TEXT : public HISTORY_DEFERRED_TEXT
{
public:
    explicit SNAPSHOT_HISTORY_TEXT( BOARD_HISTORY_TEXT::SNAPSHOT aSnapshot ) :
            m_snapshot( std::move( aSnapshot ) )
    {
    }

    const std::string& Text() const override
    {
        std::call_once( m_once,
                        [this]()
                        {
                            m_text = m_snapshot.Join();
                        } );

        return m_text;
    }

private:
    const BOARD_HISTORY_TEXT::SNAPSHOT m_snapshot;
    mutable std::once_flag             m_once;
    mutable std::string                m_text;
};
} // namespace


HISTORY_PIECE BOARD_HISTORY_TEXT::MakeHistoryPiece( SNAPSHOT aSnapshot )
{
    return HISTORY_PIECE( std::make_shared<const SNAPSHOT_HISTORY_TEXT>( std::move( aSnapshot ) ) );
}


size_t BOARD_HISTORY_TEXT::SNAPSHOT::DeferredCount() const
{
    const std::vector<PIECE> pieces = Pieces();

    return static_cast<size_t>( std::count_if( pieces.begin(), pieces.end(),
                                               []( const PIECE& aPiece )
                                               {
                                                   return aPiece->IsDeferred();
                                               } ) );
}


bool BOARD_HISTORY_TEXT::ENTRY_ORDER::operator()( const ENTRY* aFirst, const ENTRY* aSecond ) const
{
    return PCB_IO_KICAD_SEXPR::BOARD_FILE_ORDER{ static_cast<FILE_SECTION>( m_section ) }( aFirst->m_item,
                                                                                           aSecond->m_item );
}


BOARD_HISTORY_TEXT::BOARD_HISTORY_TEXT( BOARD& aBoard ) :
        m_board( aBoard )
{
    for( int section = 0; section < PCB_IO_KICAD_SEXPR::BOARD_FILE_SECTION_COUNT; ++section )
        m_sections.emplace_back( ENTRY_ORDER{ section } );

    m_board.AddListener( this );
}


BOARD_HISTORY_TEXT::~BOARD_HISTORY_TEXT()
{
    m_board.RemoveListener( this );
    clear();
}


void BOARD_HISTORY_TEXT::Start()
{
    if( m_isStarted )
        return;

    m_writer = std::make_unique<PCB_IO_KICAD_SEXPR>();
    m_isStarted = true;
    m_isScanPending = true;
    m_isNoticeSinceModification = false;
    ++m_changeCount;
}


void BOARD_HISTORY_TEXT::InvalidateAll()
{
    invalidate( REASON::REQUESTED );
}


void BOARD_HISTORY_TEXT::invalidate( REASON aReason )
{
    if( !m_isStarted )
        return;

    const char* reason = "";

    switch( aReason )
    {
    case REASON::UNANNOUNCED_MODIFICATION:
        ++m_counters.m_unannouncedModifications;
        reason = "a modification no item notice preceded";
        break;

    case REASON::BOARD_STATE:
        ++m_counters.m_boardStateChanges;
        reason = "the board state item texts read changed";
        break;

    case REASON::UNKNOWN_ITEM:
        ++m_counters.m_unknownItems;
        reason = "a notice for an item the cache never heard added";
        break;

    case REASON::REQUESTED:
        ++m_counters.m_requested;
        reason = "asked to";
        break;
    }

    wxLogTrace( traceBoardHistoryText, wxT( "emptied: %s" ), reason );

    clear();
    m_isScanPending = true;
    ++m_changeCount;
}


void BOARD_HISTORY_TEXT::clear()
{
    // The sections point into the entries, so they go first
    for( SECTION& section : m_sections )
        section.clear();

    ++m_placementCount;
    m_preparedItemPieces.reset();
    m_preparedFootprints.clear();

    m_entries.clear();
    m_dirtyQueue.clear();
    m_dirtyCount = 0;
    m_partialItem = nullptr;
    resetPartialFootprint();
    m_groupOfMember.clear();
    m_volatileItems.clear();
}


void BOARD_HISTORY_TEXT::scan()
{
    clear();
    readBoardState( m_boardState );

    auto list = [&]( const auto& aContainer, FILE_SECTION aSection )
    {
        for( BOARD_ITEM* item : aContainer )
        {
            wxASSERT_MSG( PCB_IO_KICAD_SEXPR::GetBoardFileSection( item->Type() ) == aSection,
                          wxT( "an item's type and its board container disagree on its file section" ) );

            addEntry( item, static_cast<int>( aSection ) );
        }
    };

    m_entries.reserve( m_board.Footprints().size() + m_board.Drawings().size() + m_board.Points().size()
                       + m_board.Tracks().size() + m_board.Zones().size() + m_board.Groups().size()
                       + m_board.Generators().size() + m_board.Constraints().size() );

    list( m_board.Footprints(), FILE_SECTION::FOOTPRINTS );
    list( m_board.Drawings(), FILE_SECTION::DRAWINGS );
    list( m_board.Points(), FILE_SECTION::POINTS );
    list( m_board.Tracks(), FILE_SECTION::TRACKS );
    list( m_board.Zones(), FILE_SECTION::ZONES );
    list( m_board.Groups(), FILE_SECTION::GROUPS );
    list( m_board.Generators(), FILE_SECTION::GENERATORS );
    list( m_board.Constraints(), FILE_SECTION::CONSTRAINTS );

    m_isScanPending = false;
    ++m_counters.m_scans;

    wxLogTrace( traceBoardHistoryText, wxT( "listed %zu items" ), m_entries.size() );
}


void BOARD_HISTORY_TEXT::OnBoardModified()
{
    if( !m_isStarted )
    {
        Start();
        return;
    }

    // What a partly formatted footprint has is trusted across no modification, announced or not
    RestartPartialFootprint();

    if( m_isScanPending )
    {
        // Every item will be formatted as it is when its turn comes
    }
    else if( !m_isNoticeSinceModification )
    {
        invalidate( REASON::UNANNOUNCED_MODIFICATION );
    }
    else if( hasBoardStateChanged() )
    {
        invalidate( REASON::BOARD_STATE );
    }
    else
    {
        // Their text depends on other items' fields, through text variables
        for( const BOARD_ITEM* item : m_volatileItems )
            markDirtyByAddress( item );
    }

    m_isNoticeSinceModification = false;
}


bool BOARD_HISTORY_TEXT::IsDirty( const BOARD_ITEM* aItem ) const
{
    if( m_isScanPending )
        return true;

    auto position = m_entries.find( aItem );
    return position != m_entries.end() && position->second.m_isDirty;
}


std::vector<const BOARD_ITEM*> BOARD_HISTORY_TEXT::GetDirtyItems() const
{
    std::vector<const BOARD_ITEM*> items;

    for( const auto& [item, entry] : m_entries )
    {
        if( entry.m_isDirty )
            items.push_back( item );
    }

    return items;
}


void BOARD_HISTORY_TEXT::keepIfSlow( const BOARD_ITEM* aItem, std::chrono::steady_clock::time_point aStart,
                                     long long aProcessorStart )
{
    const long long wall =
            std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now() - aStart ).count();
    const long long processor = m_processorClock() - aProcessorStart;

    if( processor < 0 || wall - processor <= std::chrono::nanoseconds( SLOW_ITEM_WAIT ).count() )
        return;

    SLOW_ITEM slow;
    slow.m_class = aItem->GetClass();
    slow.m_wallNs = wall;
    slow.m_processorNs = processor;

    // A zone's fills are copied whole when it is formatted, so their size says whether a copy could be what waited
    if( aItem->Type() == PCB_ZONE_T )
    {
        const ZONE* zone = static_cast<const ZONE*>( aItem );

        for( PCB_LAYER_ID layer : zone->GetLayerSet().Seq() )
        {
            if( std::shared_ptr<SHAPE_POLY_SET> fill = zone->GetFilledPolysList( layer ) )
                slow.m_fillPoints += fill->FullPointCount();
        }
    }

    m_slowItems.push_back( std::move( slow ) );
}


bool BOARD_HISTORY_TEXT::CatchUp( std::chrono::microseconds aBudget )
{
    if( !m_isStarted )
        return false;

    using CLOCK = std::chrono::steady_clock;

    const CLOCK::time_point start = CLOCK::now();

    ++m_counters.m_slices;

    // The track order compares net names, so a rename the cache has not heard must not reach a comparison
    if( !m_isScanPending && haveNetNamesChanged() )
        invalidate( REASON::BOARD_STATE );

    while( true )
    {
        if( m_isScanPending )
        {
            scan();
        }
        else
        {
            ENTRY* next = nullptr;

            // A footprint begun in parts goes on before anything else, so only one is ever partly formatted
            if( m_partialItem )
            {
                auto position = m_entries.find( m_partialItem );

                wxASSERT_MSG( position != m_entries.end() && position->second.m_isDirty,
                              wxT( "the footprint in parts is not a dirty entry" ) );

                if( position != m_entries.end() && position->second.m_isDirty )
                    next = &position->second;
                else
                    m_partialItem = nullptr;
            }

            while( !m_dirtyQueue.empty() && !next )
            {
                auto position = m_entries.find( m_dirtyQueue.front() );
                m_dirtyQueue.pop_front();

                if( position != m_entries.end() && position->second.m_isDirty )
                    next = &position->second;
            }

            if( !next )
                break;

            // Timed only while someone traces the slices (SetProcessorClock)
            const bool              isTimed = m_processorClock != nullptr;
            const CLOCK::time_point itemStart = isTimed ? CLOCK::now() : CLOCK::time_point();
            const long long         processorStart = isTimed ? m_processorClock() : 0;
            BOARD_ITEM* const       item = next->m_item;
            bool                    isWhole = true;

            if( isFormattedInParts( *next ) )
                isWhole = formatFootprintPart( *next, start, aBudget );
            else
                formatAndPlace( *next );

            if( isTimed )
                keepIfSlow( item, itemStart, processorStart );

            // Not whole means the budget is spent
            if( !isWhole )
                break;
        }

        if( CLOCK::now() - start >= aBudget )
            break;
    }

    return IsCaughtUp();
}


void BOARD_HISTORY_TEXT::CatchUpFully()
{
    while( m_isStarted && !CatchUp( std::chrono::microseconds::max() ) )
    {
    }
}


void BOARD_HISTORY_TEXT::formatAndPlace( ENTRY& aEntry )
{
    wxASSERT( aEntry.m_isDirty && !aEntry.m_isPlaced );

    aEntry.m_pieces.clear();

    const ZONE* zone = aEntry.m_item->Type() == PCB_ZONE_T ? static_cast<const ZONE*>( aEntry.m_item ) : nullptr;
    PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINES fills;

    if( zone && m_isDeferringZoneFills )
        fills = PCB_IO_KICAD_SEXPR::CopyZoneFills( zone );

    if( !fills.empty() )
    {
        // The opening and the closing read the live zone and board; the fills, most of the text, are formatted by
        // whoever first needs the piece, from this copy
        STRING_FORMATTER opening;
        m_writer->FormatZoneOpening( &opening, zone );

        STRING_FORMATTER closing;
        m_writer->FormatZoneClosing( &closing, zone );

        auto sharedFills = std::make_shared<const PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINES>( std::move( fills ) );

        aEntry.m_pieces.push_back( std::make_shared<const TEXT_PIECE>( std::move( opening.MutableString() ) ) );
        aEntry.m_pieces.push_back( std::make_shared<const TEXT_PIECE>(
                [sharedFills = std::move( sharedFills )]() mutable
                {
                    STRING_FORMATTER text;
                    PCB_IO_KICAD_SEXPR::FormatZoneFills( &text, *sharedFills );
                    sharedFills.reset();
                    return std::move( text.MutableString() );
                } ) );
        aEntry.m_pieces.push_back( std::make_shared<const TEXT_PIECE>( std::move( closing.MutableString() ) ) );
    }
    else
    {
        STRING_FORMATTER formatter;
        m_writer->FormatBoardItem( &formatter, aEntry.m_item );
        aEntry.m_pieces.push_back( std::make_shared<const TEXT_PIECE>( std::move( formatter.MutableString() ) ) );
    }

    finishAndPlace( aEntry );
}


bool BOARD_HISTORY_TEXT::isFormattedInParts( const ENTRY& aEntry ) const
{
    if( aEntry.m_item->Type() != PCB_FOOTPRINT_T )
        return false;

    if( aEntry.m_item == m_partialItem )
        return true;

    return CountFootprintChildren( static_cast<const FOOTPRINT*>( aEntry.m_item ) ) >= m_footprintPartsThreshold;
}


void BOARD_HISTORY_TEXT::listFootprintMembers( const FOOTPRINT* aFootprint, std::vector<const BOARD_ITEM*>& aMembers )
{
    aMembers.clear();
    aMembers.reserve( CountFootprintChildren( aFootprint ) );
    aMembers.insert( aMembers.end(), aFootprint->Pads().begin(), aFootprint->Pads().end() );
    aMembers.insert( aMembers.end(), aFootprint->GraphicalItems().begin(), aFootprint->GraphicalItems().end() );
    aMembers.insert( aMembers.end(), aFootprint->Points().begin(), aFootprint->Points().end() );
    aMembers.insert( aMembers.end(), aFootprint->Zones().begin(), aFootprint->Zones().end() );
    aMembers.insert( aMembers.end(), aFootprint->Groups().begin(), aFootprint->Groups().end() );
    aMembers.insert( aMembers.end(), aFootprint->Constraints().begin(), aFootprint->Constraints().end() );
}


size_t BOARD_HISTORY_TEXT::CountFootprintChildren( const FOOTPRINT* aFootprint )
{
    return aFootprint->Pads().size() + aFootprint->GraphicalItems().size() + aFootprint->Points().size()
           + aFootprint->Zones().size() + aFootprint->Groups().size() + aFootprint->Constraints().size();
}


bool BOARD_HISTORY_TEXT::formatFootprintPart( ENTRY& aEntry, std::chrono::steady_clock::time_point aStart,
                                              std::chrono::microseconds aBudget )
{
    wxASSERT( aEntry.m_isDirty && !aEntry.m_isPlaced );

    const FOOTPRINT* footprint = static_cast<const FOOTPRINT*>( aEntry.m_item );

    if( m_partialItem != aEntry.m_item )
    {
        m_partialItem = aEntry.m_item;
        resetPartialFootprint();
    }

    // Sorting the children costs about a millisecond for a footprint of ten thousand of them, so the order is kept
    // from the opening; comparing the footprint's own lists with theirs then is a few microseconds
    if( m_isPartialOpened )
    {
        listFootprintMembers( footprint, m_membersNow );

        if( m_membersNow != m_partialMembers )
            RestartPartialFootprint();
    }

    STRING_FORMATTER run;
    bool             isWhole = false;

    while( true )
    {
        if( !m_isPartialOpened )
        {
            m_writer->FormatFootprintOpening( &run, footprint );
            m_partialChildren = PCB_IO_KICAD_SEXPR::GetFootprintChildrenInFileOrder( footprint );
            listFootprintMembers( footprint, m_partialMembers );
            m_isPartialOpened = true;
            m_partialNextChild = 0;
        }
        else if( m_partialNextChild < m_partialChildren.size() )
        {
            m_writer->FormatFootprintChild( &run, m_partialChildren[m_partialNextChild++] );
        }
        else
        {
            m_writer->FormatFootprintClosing( &run, footprint );
            isWhole = true;
        }

        ++m_counters.m_footprintSteps;

        if( isWhole || std::chrono::steady_clock::now() - aStart >= aBudget )
            break;
    }

    if( !run.GetString().empty() )
        m_partialPieces.push_back( std::make_shared<const TEXT_PIECE>( std::move( run.MutableString() ) ) );

    if( !isWhole )
        return false;

    aEntry.m_pieces = std::move( m_partialPieces );
    m_partialItem = nullptr;
    resetPartialFootprint();
    ++m_counters.m_footprintsInParts;

    finishAndPlace( aEntry );
    return true;
}


void BOARD_HISTORY_TEXT::RestartPartialFootprint()
{
    if( !IsFootprintInProgress() )
        return;

    ++m_counters.m_footprintRestarts;
    wxLogTrace( traceBoardHistoryText, wxT( "a footprint partly formatted starts again" ) );
    resetPartialFootprint();
}


void BOARD_HISTORY_TEXT::resetPartialFootprint()
{
    m_partialPieces.clear();
    m_partialNextChild = 0;
    m_partialChildren.clear();
    m_partialMembers.clear();
    m_isPartialOpened = false;
}


void BOARD_HISTORY_TEXT::finishAndPlace( ENTRY& aEntry )
{
    aEntry.m_isDirty = false;
    --m_dirtyCount;
    ++m_counters.m_itemsFormatted;

    if( isGroup( aEntry.m_item ) )
        recordMembers( aEntry );

    // Only an outline font keeps a render cache, made from the text with its variables resolved.  Read over the
    // pieces made now, as one text: a zone's deferred fills hold neither.
    bool hasRenderCache = false;
    bool hasVariable = false;

    for( const PIECE& piece : aEntry.m_pieces )
    {
        if( piece->IsDeferred() )
            continue;

        const std::string& text = piece->Text();
        hasRenderCache = hasRenderCache || text.find( "(render_cache" ) != std::string::npos;
        hasVariable = hasVariable || text.find( "${" ) != std::string::npos;
    }

    aEntry.m_isVolatile = hasRenderCache && hasVariable;

    if( aEntry.m_isVolatile )
        m_volatileItems.insert( aEntry.m_item );
    else
        m_volatileItems.erase( aEntry.m_item );

    // Every item placed in the section is alive and unchanged since it was placed, so the comparisons are sound
    auto [position, isInserted] = m_sections[aEntry.m_section].insert( &aEntry );

    wxASSERT_MSG( isInserted, wxT( "two items of a board file section compare equal" ) );

    if( isInserted )
    {
        aEntry.m_position = position;
        aEntry.m_isPlaced = true;
        ++m_placementCount;
    }
}


std::shared_ptr<const std::vector<BOARD_HISTORY_TEXT::PIECE>> BOARD_HISTORY_TEXT::itemPieces()
{
    wxASSERT( IsCaughtUp() );

    if( m_preparedItemPieces && m_preparedPlacementCount == m_placementCount )
        return m_preparedItemPieces;

    auto pieces = std::make_shared<std::vector<PIECE>>();
    pieces->reserve( m_entries.size() );

    for( const SECTION& section : m_sections )
    {
        for( const ENTRY* entry : section )
        {
            for( const PIECE& piece : entry->m_pieces )
            {
                if( piece->IsDeferred() || !piece->Text().empty() )
                    pieces->push_back( piece );
            }
        }
    }

    // The closing reads the footprints in file order, which change only as their entries change place
    m_preparedFootprints.clear();
    m_preparedFootprints.reserve( m_sections[static_cast<int>( FILE_SECTION::FOOTPRINTS )].size() );

    for( const ENTRY* entry : m_sections[static_cast<int>( FILE_SECTION::FOOTPRINTS )] )
        m_preparedFootprints.push_back( entry->m_item );

    m_preparedItemPieces = std::move( pieces );
    m_preparedPlacementCount = m_placementCount;
    return m_preparedItemPieces;
}


bool BOARD_HISTORY_TEXT::PrepareSnapshot()
{
    if( !IsCaughtUp() || IsSnapshotPrepared() )
        return false;

    itemPieces();
    return true;
}


bool BOARD_HISTORY_TEXT::IsSnapshotPrepared() const
{
    return IsCaughtUp() && m_preparedItemPieces && m_preparedPlacementCount == m_placementCount;
}


std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> BOARD_HISTORY_TEXT::TakeSnapshot()
{
    if( !IsCaughtUp() )
        return std::nullopt;

    // This formats the opening, which the snapshot uses
    if( hasBoardStateChanged() )
    {
        invalidate( REASON::BOARD_STATE );
        return std::nullopt;
    }

    SNAPSHOT snapshot;
    snapshot.m_opening = std::make_shared<const TEXT_PIECE>( m_boardState.m_opening );

    // An item's pieces change only as it leaves its place and enters it again, so a list prepared since the last
    // change of place is the list now
    snapshot.m_itemPieces = itemPieces();

    STRING_FORMATTER closing;
    m_writer->FormatBoardClosing( &closing, &m_board, m_preparedFootprints );
    snapshot.m_closing = std::make_shared<const TEXT_PIECE>( std::move( closing.MutableString() ) );

    snapshot.m_changeCount = m_changeCount;
    return snapshot;
}


std::optional<std::string> BOARD_HISTORY_TEXT::GetText()
{
    std::optional<SNAPSHOT> snapshot = TakeSnapshot();

    if( !snapshot )
        return std::nullopt;

    return snapshot->Join();
}


std::optional<BOARD_HISTORY_TEXT::TEXT_DIFFERENCE> BOARD_HISTORY_TEXT::FirstDifference( const std::string& aKept,
                                                                                        const std::string& aOther )
{
    if( aKept == aOther )
        return std::nullopt;

    const size_t common = std::min( aKept.size(), aOther.size() );
    const size_t offset = static_cast<size_t>(
            std::mismatch( aKept.begin(), aKept.begin() + common, aOther.begin() ).first - aKept.begin() );

    return TEXT_DIFFERENCE{ offset, aKept.size(), aOther.size(), EscapedExcerpt( aOther, offset ) };
}


std::string BOARD_HISTORY_TEXT::EscapedExcerpt( const std::string& aText, size_t aOffset )
{
    const size_t start = std::min( aText.size(), aOffset > EXCERPT_BYTES / 2 ? aOffset - EXCERPT_BYTES / 2 : 0 );
    const size_t end = std::min( aText.size(), start + EXCERPT_BYTES );
    std::string  escaped;

    for( size_t ii = start; ii < end; ++ii )
    {
        const unsigned char byte = static_cast<unsigned char>( aText[ii] );

        if( byte == '\\' || byte == '\'' )
        {
            escaped += '\\';
            escaped += static_cast<char>( byte );
        }
        else if( byte == '\n' )
        {
            escaped += "\\n";
        }
        else if( byte == '\t' )
        {
            escaped += "\\t";
        }
        else if( byte < ' ' || byte > '~' )
        {
            static const char digits[] = "0123456789abcdef";

            escaped += "\\x";
            escaped += digits[byte >> 4];
            escaped += digits[byte & 0x0f];
        }
        else
        {
            escaped += static_cast<char>( byte );
        }
    }

    return escaped;
}


std::optional<BOARD_HISTORY_TEXT::TEXT_DIFFERENCE> BOARD_HISTORY_TEXT::CompareWithWholeFormat()
{
    std::optional<std::string> kept = GetText();

    if( !kept )
        return std::nullopt;

    // A writer of its own, so the comparison opens the board afresh and shares nothing with the kept texts' writer
    PCB_IO_KICAD_SEXPR writer;
    STRING_FORMATTER   whole;

    writer.FormatBoardToFormatter( &whole, &m_board );
    return FirstDifference( *kept, whole.GetString() );
}


BOARD_ITEM* BOARD_HISTORY_TEXT::topLevelOf( BOARD_ITEM* aItem ) const
{
    BOARD_ITEM* item = aItem;

    // A table cell is in a table, which may be in a footprint: no chain is longer
    for( int depth = 0; item && depth < 8; ++depth )
    {
        BOARD_ITEM_CONTAINER* parent = item->GetParent();

        if( parent == &m_board )
            return item;

        item = parent;
    }

    return nullptr;
}


BOARD_HISTORY_TEXT::ENTRY& BOARD_HISTORY_TEXT::addEntry( BOARD_ITEM* aItem, int aSection )
{
    ENTRY& entry = m_entries[aItem];

    entry.m_item = aItem;
    entry.m_section = aSection;
    markDirty( entry );
    return entry;
}


void BOARD_HISTORY_TEXT::markDirty( ENTRY& aEntry )
{
    // A notice for a partly formatted footprint, or for one of its children, throws its text away
    if( aEntry.m_item == m_partialItem )
        RestartPartialFootprint();

    // Leaving the order needs no comparison, so an item whose sort key has already changed leaves cleanly
    if( aEntry.m_isPlaced )
    {
        m_sections[aEntry.m_section].erase( aEntry.m_position );
        aEntry.m_isPlaced = false;
        ++m_placementCount;
    }

    if( !aEntry.m_isDirty )
    {
        aEntry.m_isDirty = true;
        ++m_dirtyCount;
        m_dirtyQueue.push_back( aEntry.m_item );
    }
}


void BOARD_HISTORY_TEXT::markDirtyByAddress( const EDA_ITEM* aItem )
{
    // Found by address alone, so this is safe for an item that may no longer exist
    auto position = m_entries.find( static_cast<const BOARD_ITEM*>( aItem ) );

    if( position != m_entries.end() )
        markDirty( position->second );
}


void BOARD_HISTORY_TEXT::eraseEntry( std::unordered_map<const BOARD_ITEM*, ENTRY>::iterator aPosition )
{
    ENTRY& entry = aPosition->second;

    if( entry.m_isPlaced )
    {
        m_sections[entry.m_section].erase( entry.m_position );
        ++m_placementCount;
    }

    if( entry.m_isDirty )
        --m_dirtyCount;

    if( entry.m_item == m_partialItem )
    {
        m_partialItem = nullptr;
        resetPartialFootprint();
    }

    forgetMembers( entry );
    m_volatileItems.erase( entry.m_item );
    m_entries.erase( aPosition );
}


void BOARD_HISTORY_TEXT::markGroupsDirty( BOARD_ITEM* aItem, bool aIsAlive )
{
    // A group's text lists its members and its place in the order follows their layers, so it changes with them.
    // Nested groups are short chains; the visited set only guards against a cycle.
    std::unordered_set<const EDA_ITEM*> visited;
    const EDA_ITEM*                     member = aItem;

    while( true )
    {
        auto position = m_groupOfMember.find( member );

        if( position == m_groupOfMember.end() || !visited.insert( position->second ).second )
            break;

        markDirtyByAddress( position->second );
        member = position->second;
    }

    if( !aIsAlive )
        return;

    for( EDA_GROUP* group = aItem->GetParentGroup(); group; )
    {
        EDA_ITEM* groupItem = group->AsEdaItem();

        if( !visited.insert( groupItem ).second )
            break;

        markDirtyByAddress( groupItem );
        group = groupItem->GetParentGroup();
    }
}


void BOARD_HISTORY_TEXT::recordMembers( ENTRY& aGroupEntry )
{
    forgetMembers( aGroupEntry );

    const PCB_GROUP* group = static_cast<const PCB_GROUP*>( aGroupEntry.m_item );

    for( const EDA_ITEM* member : group->GetItems() )
    {
        m_groupOfMember[member] = aGroupEntry.m_item;
        aGroupEntry.m_members.push_back( member );
    }
}


void BOARD_HISTORY_TEXT::forgetMembers( ENTRY& aGroupEntry )
{
    for( const EDA_ITEM* member : aGroupEntry.m_members )
    {
        auto position = m_groupOfMember.find( member );

        if( position != m_groupOfMember.end() && position->second == aGroupEntry.m_item )
            m_groupOfMember.erase( position );
    }

    aGroupEntry.m_members.clear();
}


void BOARD_HISTORY_TEXT::noteAddedOrChanged( BOARD_ITEM* aItem, bool aIsAdded )
{
    // Before the start nothing is kept, and after an invalidation the next scan reads the board as it is then
    if( !m_isStarted || m_isScanPending || !aItem )
        return;

    BOARD_ITEM* top = topLevelOf( aItem );

    if( !top )
        return;

    std::optional<FILE_SECTION> section = PCB_IO_KICAD_SEXPR::GetBoardFileSection( top->Type() );

    if( !section ) // a marker or a net: not in the file's items
        return;

    m_isNoticeSinceModification = true;
    ++m_changeCount;

    auto position = m_entries.find( top );

    if( position != m_entries.end() )
    {
        markDirty( position->second );
    }
    else if( aIsAdded && top == aItem )
    {
        addEntry( top, static_cast<int>( *section ) );
    }
    else if( top->GetFlags() & STRUCT_DELETED )
    {
        // A change reported for an item already taken off the board, such as a removed footprint's
        return;
    }
    else
    {
        // An item on the board that was never announced: the cache cannot know what else it missed
        invalidate( REASON::UNKNOWN_ITEM );
        return;
    }

    markGroupsDirty( top, true );
}


void BOARD_HISTORY_TEXT::noteRemoved( BOARD_ITEM* aItem )
{
    if( !m_isStarted || m_isScanPending || !aItem )
        return;

    // The item is still alive here: a commit frees what it removed only after the listeners have heard
    auto position = m_entries.find( aItem );

    if( position != m_entries.end() )
    {
        m_isNoticeSinceModification = true;
        ++m_changeCount;
        markGroupsDirty( aItem, true );
        eraseEntry( position );
        return;
    }

    // A child of a footprint or a table taken off on its own changes its parent's text
    BOARD_ITEM* top = topLevelOf( aItem );

    if( top && top != aItem )
    {
        auto parent = m_entries.find( top );

        if( parent != m_entries.end() )
        {
            m_isNoticeSinceModification = true;
            ++m_changeCount;
            markDirty( parent->second );
            markGroupsDirty( top, true );
        }
    }
}


void BOARD_HISTORY_TEXT::readBoardState( BOARD_STATE& aState )
{
    STRING_FORMATTER opening;

    // This also binds the writer to the board, which the item texts read
    m_writer->FormatBoardOpening( &opening, &m_board );
    aState.m_opening = std::move( opening.MutableString() );

    aState.m_netNames.clear();

    for( const NETINFO_ITEM* net : m_board.GetNetInfo() )
        aState.m_netNames[net] = net->GetNetname();

    aState.m_embeddedFiles = readEmbeddedFiles();
}


std::string BOARD_HISTORY_TEXT::readEmbeddedFiles() const
{
    const EMBEDDED_FILES* files = m_board.GetEmbeddedFiles();
    std::string           description = files->GetAreFontsEmbedded() ? "fonts embedded\n" : "fonts not embedded\n";

    for( const auto& [name, file] : files->EmbeddedFileMap() )
    {
        description += name.ToStdString( wxConvUTF8 );
        description += '\t';
        description += file->data_hash;
        description += '\t';
        description += std::to_string( static_cast<int>( file->type ) );
        description += '\n';
    }

    return description;
}


bool BOARD_HISTORY_TEXT::haveNetNamesChanged()
{
    bool hasChanged = false;

    for( const NETINFO_ITEM* net : m_board.GetNetInfo() )
    {
        auto [position, isNew] = m_boardState.m_netNames.try_emplace( net, net->GetNetname() );

        // A new net changes no text already kept; a kept net under another name changes every item on it
        if( !isNew && position->second != net->GetNetname() )
        {
            position->second = net->GetNetname();
            hasChanged = true;
        }
    }

    return hasChanged;
}


bool BOARD_HISTORY_TEXT::hasBoardStateChanged()
{
    const std::string previousOpening = std::move( m_boardState.m_opening );
    const std::string previousEmbeddedFiles = std::move( m_boardState.m_embeddedFiles );

    STRING_FORMATTER opening;
    m_writer->FormatBoardOpening( &opening, &m_board );
    m_boardState.m_opening = std::move( opening.MutableString() );

    // Read after the opening, which may embed the board's fonts
    m_boardState.m_embeddedFiles = readEmbeddedFiles();

    const bool haveNamesChanged = haveNetNamesChanged();

    return haveNamesChanged || m_boardState.m_opening != previousOpening
           || m_boardState.m_embeddedFiles != previousEmbeddedFiles;
}


void BOARD_HISTORY_TEXT::OnBoardItemAdded( BOARD&, BOARD_ITEM* aBoardItem )
{
    noteAddedOrChanged( aBoardItem, true );
}


void BOARD_HISTORY_TEXT::OnBoardItemsAdded( BOARD&, std::vector<BOARD_ITEM*>& aBoardItems )
{
    for( BOARD_ITEM* item : aBoardItems )
        noteAddedOrChanged( item, true );
}


void BOARD_HISTORY_TEXT::OnBoardItemRemoved( BOARD&, BOARD_ITEM* aBoardItem )
{
    noteRemoved( aBoardItem );
}


void BOARD_HISTORY_TEXT::OnBoardItemsRemoved( BOARD&, std::vector<BOARD_ITEM*>& aBoardItems )
{
    for( BOARD_ITEM* item : aBoardItems )
        noteRemoved( item );
}


void BOARD_HISTORY_TEXT::OnBoardItemChanged( BOARD&, BOARD_ITEM* aBoardItem )
{
    noteAddedOrChanged( aBoardItem, false );
}


void BOARD_HISTORY_TEXT::OnBoardItemsChanged( BOARD&, std::vector<BOARD_ITEM*>& aBoardItems )
{
    for( BOARD_ITEM* item : aBoardItems )
        noteAddedOrChanged( item, false );
}


void BOARD_HISTORY_TEXT::OnBoardNetSettingsChanged( BOARD& )
{
    // The net settings (net classes) are in no item's text, and the DRC engine and every save announce them, so
    // only a rename matters here
    if( m_isStarted && !m_isScanPending && haveNetNamesChanged() )
        invalidate( REASON::BOARD_STATE );
}


void BOARD_HISTORY_TEXT::OnBoardCompositeUpdate( BOARD&, std::vector<BOARD_ITEM*>& aAddedItems,
                                                 std::vector<BOARD_ITEM*>& aRemovedItems,
                                                 std::vector<BOARD_ITEM*>& aChangedItems )
{
    for( BOARD_ITEM* item : aAddedItems )
        noteAddedOrChanged( item, true );

    for( BOARD_ITEM* item : aRemovedItems )
        noteRemoved( item );

    for( BOARD_ITEM* item : aChangedItems )
        noteAddedOrChanged( item, false );
}
