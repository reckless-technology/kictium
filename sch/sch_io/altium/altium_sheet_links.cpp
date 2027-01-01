/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2026 KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program. If not, see
 * <https://www.gnu.org/licenses/>.
 */

#include "altium_sheet_links.h"

#include "altium_cut_nets.h"
#include "altium_sheet_nets.h"

#include <connectivity/conn_facade.h>
#include <jumper_group.h>
#include <kiid.h>
#include <lib_symbol.h>
#include <project/net_settings.h>
#include <schematic.h>
#include <sch_connection.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <string_utils.h>
#include <trigo.h>
#include <wx/crt.h>
#include <wx/regex.h>

#include <algorithm>
#include <core/kicad_algo.h>
#include <map>
#include <optional>
#include <set>


static const int STEP = schIUScale.MilsToIU( 100 );


/// The room a text takes along its line, on the 100 mil grid
static int lengthOf( const wxString& aText )
{
    return STEP * ( static_cast<int>( aText.length() ) * 6 / 10 + 2 );
}


/// True where a wire, a bus or a connection point of the drawing touches the segment, its ends included, \a aBut apart
static bool isTouched( const ALTIUM_DRAWING& aDrawing, const VECTOR2I& aStart, const VECTOR2I& aEnd,
                       const SCH_ITEM* aBut )
{
    const auto isOnSegment = [&]( const VECTOR2I& aPoint )
    {
        return IsPointOnSegment( aStart, aEnd, aPoint );
    };

    for( SCH_ITEM* item : aDrawing.Items() )
    {
        if( item == aBut )
            continue;

        if( item->Type() == SCH_LINE_T )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( isOnSegment( line->GetStartPoint() ) || isOnSegment( line->GetEndPoint() )
                || IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aStart )
                || IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), aEnd ) )
            {
                return true;
            }

            continue;
        }

        std::vector<VECTOR2I> points = item->GetConnectionPoints();

        if( item->Type() == SCH_SHEET_T )
        {
            for( const SCH_SHEET_PIN* pin : static_cast<const SCH_SHEET*>( item )->GetPins() )
                points.push_back( pin->GetPosition() );
        }

        if( std::any_of( points.begin(), points.end(), isOnSegment ) )
            return true;
    }

    return false;
}


/// True where nothing of the drawing is in \a aArea, \a aBut apart
static bool isFree( const ALTIUM_DRAWING& aDrawing, const BOX2I& aArea, const SCH_ITEM* aBut )
{
    for( const SCH_ITEM* item : aDrawing.Items() )
    {
        if( item == aBut )
            continue;

        if( item->Type() == SCH_LINE_T )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( aArea.Intersects(
                        BOX2I( line->GetStartPoint(), line->GetEndPoint() - line->GetStartPoint() ).Normalize() ) )
            {
                return false;
            }
        }
        else if( aArea.Intersects( item->GetBoundingBox() ) )
        {
            return false;
        }
    }

    return true;
}


/// A free place on the page for \a aSize, clear of the border and of the title block; none where the page is full
static std::optional<VECTOR2I> findRoom( const ALTIUM_DRAWING& aDrawing, const VECTOR2I& aSize )
{
    const VECTOR2D page = aDrawing.Screen().GetPageSettings().GetSizeIU( schIUScale.IU_PER_MILS );
    const int      margin = 5 * STEP;
    const VECTOR2I titleBlock( static_cast<int>( page.x ) - 45 * STEP, static_cast<int>( page.y ) - 16 * STEP );

    // from the bottom up, where a drawing tends to leave room
    for( int y = ( static_cast<int>( page.y ) - margin - aSize.y ) / STEP * STEP; y >= margin; y -= 2 * STEP )
    {
        for( int x = margin; x + aSize.x <= static_cast<int>( page.x ) - margin; x += 2 * STEP )
        {
            if( x + aSize.x > titleBlock.x && y + aSize.y > titleBlock.y )
                continue;

            BOX2I area( VECTOR2I( x, y ), aSize );
            area.Inflate( STEP / 2 );

            if( isFree( aDrawing, area, nullptr ) )
                return VECTOR2I( x, y );
        }
    }

    return std::nullopt;
}


/// The text a power object or hidden power pin names its net by
static wxString powerText( const SCH_SYMBOL& aSymbol, const SCH_PIN& aPin )
{
    return aSymbol.IsPower() ? aSymbol.GetField( FIELD_T::VALUE )->GetText() : aPin.GetShownName();
}


/// True where one of \a aPorts is on the wire of a point: Altium makes a power object local by such a port alone, not
/// by one that a label joins to it
static bool isOnAWireWith( const ALTIUM_SHEET_PIECES& aWires, const VECTOR2I& aPoint,
                           const std::vector<const SCH_ITEM*>& aPorts )
{
    const int piece = aWires.PieceAt( aPoint );

    return piece >= 0
           && std::any_of( aPorts.begin(), aPorts.end(),
                           [&]( const SCH_ITEM* aPort )
                           {
                               return aWires.PieceOf( aPort ) == piece;
                           } );
}


/**
 * The nets of a sheet as its drawing says them: wires or buses that touch, and the names the sheet joins by, which are
 * apart for a name of the sheet's own (a local or hierarchical label) and a name of the whole design (a global label or
 * a power object).
 */
class SHEET_NETS
{
public:
    SHEET_NETS( const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath, bool aIsBus ) :
            m_pieces( aScreen, aIsBus )
    {
        for( const SCH_ITEM* item : m_pieces.Names() )
        {
            if( item->Type() == SCH_SHEET_PIN_T )
                continue;

            const int             piece = m_pieces.PieceOf( item );
            const SCH_LABEL_BASE* label = static_cast<const SCH_LABEL_BASE*>( item );
            named( item->Type() == SCH_GLOBAL_LABEL_T, label->GetText(), piece );
        }

        if( aIsBus )
            return;

        for( const SCH_ITEM* item : aScreen.Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            for( const SCH_PIN* pin : symbol->GetPins( &aPath ) )
            {
                if( !pin->IsGlobalPower() )
                    continue;

                if( const int piece = m_pieces.PieceAt( pin->GetPosition() ); piece >= 0 )
                {
                    named( true,
                           symbol->IsPower() ? symbol->GetField( FIELD_T::VALUE )->GetText() : pin->GetShownName(),
                           piece );
                }
            }
        }
    }

    /// The net at a point, -1 where there is none
    int NetAt( const VECTOR2I& aPoint ) const
    {
        const int piece = m_pieces.PieceAt( aPoint );
        return piece < 0 ? -1 : find( piece );
    }

    /// A name of a net, one of the whole design before one of the sheet; none for a net with no name
    std::optional<wxString> NameOfNet( int aNet ) const
    {
        std::optional<wxString> name;

        for( const auto& [key, piece] : m_pieceOfName )
        {
            // the names of the sheet come first
            if( find( piece ) == aNet && ( key.first || !name ) )
                name = key.second;

            if( key.first && name )
                break;
        }

        return name;
    }

    /// True where the net at a point is the one the design's name \a aName names
    bool IsOfGlobalNameAt( const VECTOR2I& aPoint, const wxString& aName ) const
    {
        const int piece = m_pieces.PieceAt( aPoint );
        auto      found = m_pieceOfName.find( { true, aName } );

        return piece >= 0 && found != m_pieceOfName.end() && find( found->second ) == find( piece );
    }

private:
    void named( bool aIsGlobal, const wxString& aName, int aPiece )
    {
        auto [found, isFirst] = m_pieceOfName.emplace( std::make_pair( aIsGlobal, aName ), aPiece );

        if( !isFirst && find( aPiece ) != find( found->second ) )
            m_joined[find( aPiece )] = find( found->second );
    }

    int find( int aPiece ) const
    {
        for( auto found = m_joined.find( aPiece ); found != m_joined.end() && found->second != aPiece;
             found = m_joined.find( aPiece ) )
        {
            aPiece = found->second;
        }

        return aPiece;
    }

    ALTIUM_SHEET_PIECES                      m_pieces;
    std::map<std::pair<bool, wxString>, int> m_pieceOfName;
    std::map<int, int>                       m_joined;
};


/**
 * True where the sheet has a local or hierarchical label of a net that is not the one of the whole design's name: a
 * stub of that name, or of a bus that holds it, has net labels which Altium joins to the label by name alone.
 */
static bool hasOtherNetOfName( const SCHEMATIC& aSchematic, const SCH_SHEET_PATH& aPath, const wxString& aName )
{
    std::vector<wxString> names; // of the nets a stub of the name carries

    if( !NET_SETTINGS::ParseBusVector( aName, nullptr, &names ) )
        names = { aName };

    for( KICAD_T type : { SCH_LABEL_T, SCH_HIER_LABEL_T } )
    {
        for( const SCH_ITEM* item : aPath.LastScreen()->Items().OfType( type ) )
        {
            const SCH_LABEL_BASE* label = static_cast<const SCH_LABEL_BASE*>( item );
            const auto            connection = aSchematic.Connectivity().Connection( label->m_Uuid, aPath.Path() );

            if( !connection )
                continue;

            // each name the label gives the sheet, and the net's name, which is the same for the whole design's
            std::vector<std::pair<wxString, wxString>> nets;

            if( connection->IsBus() )
            {
                for( const SCH_CONNECTIVITY::NET_VIEW& member : connection->Members().leaves )
                    nets.emplace_back( member.Name( true ), member.Name() );
            }
            else
            {
                nets.emplace_back( label->GetText(), connection->Name() );
            }

            for( const auto& [own, net] : nets )
            {
                if( own != net && alg::contains( names, own ) )
                    return true;
            }
        }
    }

    return false;
}


/// Reports two pins of a part at one point of which one is of no connection: KiCad leaves them apart, Altium does not
static void reportPinsAtOnePoint( const SCH_SHEET_PATH& aPath, std::vector<wxString>& aNotKept )
{
    for( const SCH_ITEM* item : aPath.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
    {
        const SCH_SYMBOL*                             symbol = static_cast<const SCH_SYMBOL*>( item );
        std::map<std::pair<int, int>, const SCH_PIN*> at;

        for( const SCH_PIN* pin : symbol->GetPins( &aPath ) )
        {
            const auto [found, isFirst] =
                    at.emplace( std::make_pair( pin->GetPosition().x, pin->GetPosition().y ), pin );
            const SCH_PIN* other = found->second;

            if( isFirst || other->GetNumber() == pin->GetNumber()
                || ( pin->GetType() != ELECTRICAL_PINTYPE::PT_NC && other->GetType() != ELECTRICAL_PINTYPE::PT_NC ) )
            {
                continue;
            }

            wxString first = other->GetNumber();
            wxString second = pin->GetNumber();

            if( second < first )
                std::swap( first, second );

            aNotKept.push_back(
                    wxString::Format( wxS( "pins %s and %s of %s (at one point, where Altium connects them)" ), first,
                                      second, symbol->GetRef( &aPath ) ) );
        }
    }
}


/// A power object which shows the name it is given as a bar, whatever the name
static std::unique_ptr<SCH_SYMBOL> barPowerObject( const wxString& aName, const SCH_SHEET_PATH& aPath )
{
    // the writer takes the style of a power port from the end of the symbol's name
    const LIB_ID id( wxEmptyString, wxS( "ALTIUM_BAR" ) );
    LIB_SYMBOL   library( id.GetLibItemName() );
    library.SetGlobalPower();

    SCH_PIN* pin = new SCH_PIN( &library );
    pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_IN );
    pin->SetNumber( wxS( "1" ) );
    pin->SetName( aName );
    pin->SetLength( 0 );
    library.AddDrawItem( pin );

    auto symbol = std::make_unique<SCH_SYMBOL>( library, id, &aPath, 1 );
    symbol->GetField( FIELD_T::VALUE )->SetText( aName );
    symbol->SetOrientation( SYM_ORIENT_90 ); // away from a wire that comes from the left

    return symbol;
}


/// A name of \a aNames that Altium may take for \a aName, which differs from it in case alone
template <typename NAMES>
static bool hasNameInOtherCase( const NAMES& aNames, const wxString& aName )
{
    return std::any_of( aNames.begin(), aNames.end(),
                        [&]( const auto& aEntry )
                        {
                            return aEntry.first != aName && aEntry.first.CmpNoCase( aName ) == 0;
                        } );
}


/// The pins of a symbol which it joins inside itself, a list for each join, as KiCad's connectivity reads them
static std::vector<std::vector<const SCH_PIN*>> jumperedPins( const SCH_SYMBOL& aSymbol, const SCH_SHEET_PATH& aPath,
                                                              bool& aIsAcrossUnits )
{
    std::vector<std::vector<const SCH_PIN*>> joins;
    const LIB_SYMBOL*                        library = aSymbol.GetLibSymbolRef().get();

    if( !library )
        return joins;

    const std::vector<const SCH_PIN*> pins = aSymbol.GetPins( &aPath );

    if( library->GetDuplicatePinNumbersAreJumpers() )
    {
        std::map<wxString, std::vector<const SCH_PIN*>> numbered;

        for( const SCH_PIN* pin : pins )
            numbered[pin->GetNumber()].push_back( pin );

        for( const auto& [number, group] : numbered )
            joins.push_back( group );
    }

    for( const JUMPER_GROUP& group : library->JumperPinGroups().GetAll() )
    {
        std::vector<const SCH_PIN*> joined;
        size_t                      missing = 0;

        for( const wxString& number : group.GetNames() )
        {
            auto found = std::find_if( pins.begin(), pins.end(),
                                       [&]( const SCH_PIN* aPin )
                                       {
                                           return aPin->GetNumber() == number
                                                  || alg::contains( aPin->GetStackedPinNumbers(), number );
                                       } );

            if( found == pins.end() )
                missing++;
            else if( !alg::contains( joined, *found ) )
                joined.push_back( *found );
        }

        aIsAcrossUnits = aIsAcrossUnits || ( missing && !joined.empty() && library->GetUnitCount() > 1 );
        joins.push_back( joined );
    }

    return joins;
}


/// The way a label at a pin's end reads, away from the symbol
static SPIN_STYLE awayFromSymbol( const SCH_PIN& aPin, const SCH_SYMBOL& aSymbol )
{
    switch( aPin.PinDrawOrient( aSymbol.GetTransform() ) )
    {
    case PIN_ORIENTATION::PIN_RIGHT: return SPIN_STYLE::LEFT;
    case PIN_ORIENTATION::PIN_UP: return SPIN_STYLE::BOTTOM;
    case PIN_ORIENTATION::PIN_DOWN: return SPIN_STYLE::UP;
    default: return SPIN_STYLE::RIGHT;
    }
}


void ALTIUM_SHEET_LINKS::joinJumpers( const SCH_SHEET_LIST& aHierarchy )
{
    std::set<const SCH_SCREEN*> done;

    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        SCH_SCREEN* screen = path.LastScreen();

        if( !done.insert( screen ).second )
            continue;

        std::map<wxString, const SCH_SYMBOL*> symbols; // by reference, for an order that is the design's

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );
            const LIB_SYMBOL* library = symbol->GetLibSymbolRef().get();

            if( library
                && ( library->GetDuplicatePinNumbersAreJumpers() || !library->JumperPinGroups().GetAll().empty() ) )
            {
                symbols.emplace( symbol->GetRef( &path ) + wxS( " " ) + symbol->m_Uuid.AsString(), symbol );
            }
        }

        if( symbols.empty() )
            continue;

        const SHEET_NETS nets( *screen, path, false );

        for( const auto& [key, symbol] : symbols )
        {
            bool isAcrossUnits = false;

            for( const std::vector<const SCH_PIN*>& pins : jumperedPins( *symbol, path, isAcrossUnits ) )
            {
                std::map<int, const SCH_PIN*> apart; // the nets the pins are on, and a pin of each

                for( const SCH_PIN* pin : pins )
                    apart.emplace( nets.NetAt( pin->GetPosition() ), pin );

                if( apart.size() < 2 )
                    continue;

                std::optional<wxString> name;

                for( const auto& [net, pin] : apart )
                {
                    if( std::optional<wxString> own = nets.NameOfNet( net ); own && ( !name || *own < *name ) )
                        name = own;
                }

                if( !name )
                {
                    name = wxString::Format( wxS( "JUMPER_%s_%s" ), symbol->GetRef( &path ),
                                             pins.front()->GetNumber() );
                }

                for( const auto& [net, pin] : apart )
                {
                    auto label = std::make_unique<SCH_LABEL>( pin->GetPosition(), *name );
                    label->SetSpinStyle( awayFromSymbol( *pin, *symbol ) );
                    label->SetParent( screen );
                    add( *screen, std::move( label ) );
                }
            }

            if( isAcrossUnits )
            {
                m_notKept.push_back( wxString::Format( wxS( "jumper pins of %s on several units (Altium does not join "
                                                            "them)" ),
                                                       symbol->GetRef( &path ) ) );
            }
        }
    }
}


/// A letter or digit of ASCII, whose order is the same however a program compares names
static bool isPlain( wxUniChar aCharacter )
{
    return aCharacter.IsAscii() && wxIsalnum( aCharacter );
}


/// True where every name that begins with \a aStem sorts after \a aName whatever the case, by a letter or digit
static bool sortsAfter( const wxString& aStem, const wxString& aName )
{
    const wxString stem = aStem.Lower();
    const wxString name = aName.Lower();

    for( size_t i = 0; i < stem.length() && i < name.length(); i++ )
    {
        if( stem[i] != name[i] )
            return isPlain( name[i] ) && stem[i] > name[i];
    }

    return name.length() < stem.length();
}


/**
 * The vector buses of which the nets' names are members, as "NAME[first..last]": names which end in a number, those of
 * one stem whose numbers run on. A net which is none's member is added to \a aRest.
 */
static std::vector<wxString> busesOfNames( const std::vector<wxString>& aNets, std::vector<wxString>& aRest )
{
    static const wxRegEx numbered( wxS( "^([A-Za-z0-9_.+-]*[A-Za-z_.+-])(0|[1-9][0-9]{0,8})$" ) );

    std::map<wxString, std::map<long, wxString>> stems;

    for( const wxString& net : aNets )
    {
        long number = 0;

        if( numbered.Matches( net ) && numbered.GetMatch( net, 2 ).ToLong( &number ) )
            stems[numbered.GetMatch( net, 1 )][number] = net;
        else
            aRest.push_back( net );
    }

    std::vector<wxString> buses;

    for( const auto& [stem, numbers] : stems )
    {
        for( auto first = numbers.begin(); first != numbers.end(); )
        {
            auto last = first;

            while( std::next( last ) != numbers.end() && std::next( last )->first == last->first + 1 )
                ++last;

            if( first == last )
                aRest.push_back( first->second );
            else
                buses.push_back( wxString::Format( wxS( "%s[%ld..%ld]" ), stem, first->first, last->first ) );

            first = std::next( last );
        }
    }

    return buses;
}


void ALTIUM_SHEET_LINKS::giveRangedEntriesBuses( const SCH_SHEET_LIST& aHierarchy )
{
    const SCHEMATIC& schematic = *aHierarchy[0].LastScreen()->Schematic();
    const int        step = schIUScale.MilsToIU( 100 );
    const bool       isFlat = aHierarchy.size() < 2;

    std::set<const SCH_SCREEN*> done;

    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        SCH_SCREEN* screen = path.LastScreen();

        if( !done.insert( screen ).second )
            continue;

        const ALTIUM_DRAWING drawing( *screen, AddedTo( *screen ), LeftOutOf( *screen ) );

        std::vector<SCH_SHEET_PIN*> entries;
        std::set<wxString>          names; // every text of the sheet, so that the added bus takes none of them

        for( SCH_ITEM* item : drawing.Items() )
        {
            if( item->Type() == SCH_SHEET_T )
            {
                for( SCH_SHEET_PIN* pin : drawing.PinsOf( *static_cast<SCH_SHEET*>( item ) ) )
                {
                    if( NET_SETTINGS::ParseBusVector( UnescapeString( pin->GetText() ), nullptr, nullptr ) )
                        entries.push_back( pin );

                    names.insert( UnescapeString( pin->GetText() ) );
                }
            }
            else if( const EDA_TEXT* text = dynamic_cast<const EDA_TEXT*>( item ) )
            {
                names.insert( UnescapeString( text->GetText() ) );
            }
        }

        if( entries.empty() )
            continue;

        std::vector<const SCH_ITEM*> portLabels;

        for( const SCH_ITEM* item : drawing.OfType( SCH_HIER_LABEL_T ) )
            portLabels.push_back( item );

        for( const SCH_ITEM* item : drawing.OfType( SCH_GLOBAL_LABEL_T ) )
        {
            if( !isFlat && !m_netLabels.count( item ) )
                portLabels.push_back( item );
        }

        ALTIUM_HARNESS_TYPES         types; // those of the files are gathered as they are written
        const ALTIUM_SHEET_HARNESSES harnesses = AltiumSheetHarnesses( drawing, schematic, portLabels, types );

        if( harnesses.m_lines.empty() )
            continue;

        const ALTIUM_SHEET_PIECES buses( drawing, true );

        // in an order that is the drawing's, not the container's
        std::sort( entries.begin(), entries.end(),
                   []( const SCH_SHEET_PIN* aFirst, const SCH_SHEET_PIN* aSecond )
                   {
                       const VECTOR2I first = aFirst->GetPosition();
                       const VECTOR2I second = aSecond->GetPosition();
                       return std::tie( first.y, first.x ) < std::tie( second.y, second.x );
                   } );

        // the lines as shortened so far, by the line of the screen
        std::map<const SCH_LINE*, std::pair<VECTOR2I, VECTOR2I>> shortened;

        std::set<wxString> ownBuses; // drawn on this sheet, of the nets' own names

        for( const SCH_SHEET_PIN* entry : entries )
        {
            const VECTOR2I at = entry->GetPosition();
            const int      piece = buses.PieceOf( entry );

            // the names of the group bus the entry is on, the one its other members are listed by
            const std::vector<wxString>* nets = nullptr;

            for( const SCH_ITEM* name : buses.Names() )
            {
                auto found = harnesses.m_members.find( name );

                if( found != harnesses.m_members.end() && buses.PieceOf( name ) == piece
                    && ( !nets || name->Type() != SCH_SHEET_PIN_T ) )
                {
                    nets = &found->second;
                }
            }

            if( !nets )
                continue;

            std::vector<const SCH_LINE*> here;

            for( const SCH_LINE* line : buses.LinesOf( piece ) )
            {
                if( IsPointOnSegment( line->GetStartPoint(), line->GetEndPoint(), at ) )
                    here.push_back( line );
            }

            // the end of one straight line, long enough for a stub of the new bus and a gap to the harness
            if( here.size() != 1 || ( here[0]->GetStartPoint() != at && here[0]->GetEndPoint() != at ) )
                continue;

            const SCH_LINE* line = here[0];
            auto&     ends = shortened.try_emplace( line, line->GetStartPoint(), line->GetEndPoint() ).first->second;
            VECTOR2I& mine = ends.first == at ? ends.first : ends.second;
            const VECTOR2I other = ends.first == at ? ends.second : ends.first;
            const VECTOR2I along = other - at;

            if( mine != at || ( along.x != 0 && along.y != 0 ) )
                continue;

            const int length = std::abs( along.x ) + std::abs( along.y );
            const int stub = std::min( 2 * step, length - step );

            if( stub < step )
                continue;

            const VECTOR2I way( along.x > 0 ? 1 : along.x < 0 ? -1 : 0, along.y > 0 ? 1 : along.y < 0 ? -1 : 0 );
            const VECTOR2I stubEnd = at + way * stub;

            mine = at + way * ( stub + step );

            std::vector<wxString> members;
            NET_SETTINGS::ParseBusVector( UnescapeString( entry->GetText() ), nullptr, &members );

            const size_t                count = std::min( members.size(), nets->size() );
            const std::vector<wxString> carried( nets->begin(), nets->begin() + count );

            // Altium names a net after a member of a labeled bus rather than after a label of a wire, and of two such
            // members after the one that sorts first. So the nets' own names become members of buses of their own, and
            // the added bus has a name which sorts after them
            std::vector<wxString>       unnamed;
            const std::vector<wxString> ownOfThese = busesOfNames( carried, unnamed );

            wxString stem = wxS( "Z" );

            for( wxUniChar character : UnescapeString( static_cast<const SCH_SHEET*>( entry->GetParent() )->GetName() )
                                               + UnescapeString( entry->GetText() ).BeforeFirst( '[' ) )
            {
                if( isPlain( character ) )
                    stem += character;
            }

            const auto isAfterAll = [&]()
            {
                return std::all_of( carried.begin(), carried.end(),
                                    [&]( const wxString& aNet )
                                    {
                                        return sortsAfter( stem, aNet );
                                    } );
            };

            for( int padding = 0; padding < 3 && !isAfterAll(); padding++ )
                stem.Prepend( wxS( "Z" ) );

            // a bus name's stem ends in no digit, and no text of the sheet begins with it
            if( wxIsdigit( stem.Last() ) )
                stem += 'X';

            while( std::any_of( names.begin(), names.end(),
                                [&]( const wxString& aName )
                                {
                                    return aName.Lower().StartsWith( stem.Lower() );
                                } ) )
            {
                stem += 'X';
            }

            if( !isAfterAll() )
                unnamed = carried;

            const wxString busName = wxString::Format( wxS( "%s[0..%zu]" ), stem, members.size() - 1 );
            names.insert( busName );

            auto bus = std::make_unique<SCH_LINE>( at, LAYER_BUS );
            bus->SetEndPoint( stubEnd );
            bus->SetParent( screen );
            add( *screen, std::move( bus ) );

            auto busLabel = std::make_unique<SCH_LABEL>( stubEnd, busName );
            busLabel->SetSpinStyle( way.x ? SPIN_STYLE::RIGHT : SPIN_STYLE::UP );
            busLabel->SetParent( screen );
            add( *screen, std::move( busLabel ) );

            std::vector<wxString> drawn;

            for( const wxString& name : ownOfThese )
            {
                if( ownBuses.insert( name ).second )
                    drawn.push_back( name );
            }

            // a wire for each member, with the labels of both names, and below them the buses of the own names
            size_t longest = busName.length();

            for( const wxString& net : carried )
                longest = std::max( longest, net.length() );

            for( const wxString& name : drawn )
                longest = std::max( longest, name.length() );

            const int      share = ( static_cast<int>( longest ) * schIUScale.MilsToIU( 60 ) / step + 2 ) * step;
            const VECTOR2I size( 2 * share, static_cast<int>( count + 2 * drawn.size() ) * step );
            const VECTOR2I place =
                    AltiumFreeArea( ALTIUM_DRAWING( *screen, AddedTo( *screen ), LeftOutOf( *screen ) ), size, at );

            const auto drawLine = [&]( const VECTOR2I& aStart, int aLayer )
            {
                auto added = std::make_unique<SCH_LINE>( aStart, aLayer );
                added->SetEndPoint( aStart + VECTOR2I( 2 * share, 0 ) );
                added->SetParent( screen );
                add( *screen, std::move( added ) );
            };

            const auto drawLabel = [&]( const VECTOR2I& aAt, const wxString& aText )
            {
                auto added = std::make_unique<SCH_LABEL>( aAt, EscapeString( aText, CTX_NETNAME ) );
                added->SetSpinStyle( SPIN_STYLE::RIGHT );
                added->SetParent( screen );
                add( *screen, std::move( added ) );
            };

            for( size_t member = 0; member < count; member++ )
            {
                const VECTOR2I start = place + VECTOR2I( 0, static_cast<int>( member ) * step );

                drawLine( start, LAYER_WIRE );
                drawLabel( start, carried[member] );
                drawLabel( start + VECTOR2I( share, 0 ), wxString::Format( wxS( "%s%zu" ), stem, member ) );
            }

            for( size_t i = 0; i < drawn.size(); i++ )
            {
                const VECTOR2I start = place + VECTOR2I( 0, static_cast<int>( count + 2 * i + 1 ) * step );

                drawLine( start, LAYER_BUS );
                drawLabel( start, drawn[i] );
            }

            if( !unnamed.empty() )
            {
                wxString list;

                for( const wxString& net : unnamed )
                    list << ( list.IsEmpty() ? wxS( "" ) : wxS( ", " ) ) << net;

                m_notKept.push_back( wxString::Format( wxS( "net names %s (Altium may name these nets after the bus "
                                                            "%s, drawn for the sheet entry %s)" ),
                                                       list, busName, UnescapeString( entry->GetText() ) ) );
            }
        }

        for( const auto& [line, ends] : shortened )
        {
            if( ends.first == line->GetStartPoint() && ends.second == line->GetEndPoint() )
                continue;

            m_leftOut[screen].insert( line );

            auto rest = std::make_unique<SCH_LINE>( ends.first, LAYER_BUS );
            rest->SetEndPoint( ends.second );
            rest->SetLineWidth( line->GetLineWidth() );
            rest->SetParent( screen );
            add( *screen, std::move( rest ) );
        }
    }
}


std::set<const SCH_ITEM*> ALTIUM_SHEET_LINKS::LeftOutOf( const SCH_SCREEN& aScreen ) const
{
    auto found = m_leftOut.find( &aScreen );
    return found == m_leftOut.end() ? std::set<const SCH_ITEM*>() : found->second;
}


void ALTIUM_SHEET_LINKS::reportCutNets( const SCH_SHEET_LIST& aHierarchy )
{
    const SCHEMATIC& schematic = *aHierarchy[0].LastScreen()->Schematic();

    for( const wxString& net : AltiumCutNets( aHierarchy, schematic, *this ) )
        m_notKept.push_back( net );
}


void ALTIUM_SHEET_LINKS::add( const SCH_SCREEN& aScreen, std::unique_ptr<SCH_ITEM> aItem )
{
    m_added[&aScreen].push_back( m_items.emplace_back( std::move( aItem ) ).get() );
}


ALTIUM_SHEET_LINKS::~ALTIUM_SHEET_LINKS() = default;


std::vector<SCH_ITEM*> ALTIUM_SHEET_LINKS::AddedTo( const SCH_SCREEN& aScreen ) const
{
    auto found = m_added.find( &aScreen );
    return found == m_added.end() ? std::vector<SCH_ITEM*>() : found->second;
}


ALTIUM_SHEET_LINKS::ALTIUM_SHEET_LINKS( const SCH_SHEET_LIST& aHierarchy )
{
    std::set<const SCH_SCREEN*> seen;

    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        if( seen.insert( path.LastScreen() ).second )
            reportPinsAtOnePoint( path, m_notKept );
    }

    // On one sheet all names join as they are
    if( aHierarchy.size() < 2 )
    {
        if( !aHierarchy.empty() )
        {
            joinJumpers( aHierarchy );
            reportCutNets( aHierarchy );
        }

        return;
    }

    // where each name is: by a global label, by a power object for the whole design, of which those that a port
    // makes local, and by a power object for its sheet alone; and what a name with a variable reads on each
    struct NAME
    {
        std::set<size_t>   m_labels;
        std::set<size_t>   m_power;
        std::set<size_t>   m_local;
        std::set<size_t>   m_sheetPower;
        std::set<wxString> m_shown;
        const SCH_SYMBOL*  m_powerSymbol = nullptr;
    };

    std::map<wxString, NAME> names;
    bool                     isJoinedByEntries = false; // by the design's own sheet entries and hierarchical labels

    for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
    {
        const SCH_SHEET_PATH& path = aHierarchy[ii];
        const SCH_SCREEN*     screen = path.LastScreen();

        isJoinedByEntries = isJoinedByEntries || !screen->Items().OfType( SCH_HIER_LABEL_T ).empty();

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
            isJoinedByEntries = isJoinedByEntries || !static_cast<const SCH_SHEET*>( item )->GetPins().empty();

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_GLOBAL_LABEL_T ) )
        {
            const SCH_GLOBALLABEL* label = static_cast<const SCH_GLOBALLABEL*>( item );
            NAME&                  name = names[label->GetText()];
            name.m_labels.insert( ii );

            if( label->GetText().Contains( wxS( "${" ) ) )
                name.m_shown.insert( label->GetShownText( &path, FOR_NETNAME ) );
        }

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

            for( const SCH_PIN* pin : symbol->GetPins( &path ) )
            {
                if( !pin->IsGlobalPower() && !pin->IsLocalPower() )
                    continue;

                const wxString text = powerText( *symbol, *pin );
                NAME&          name = names[text];

                if( symbol->IsPower() && text.Contains( wxS( "${" ) ) )
                    name.m_shown.insert( symbol->GetField( FIELD_T::VALUE )->GetShownText( &path, FOR_NETNAME ) );

                if( pin->IsLocalPower() )
                {
                    name.m_sheetPower.insert( ii );
                    continue;
                }

                name.m_power.insert( ii );

                if( symbol->IsPower() )
                    name.m_powerSymbol = symbol;
            }
        }
    }

    // A bus joins its members by name: a name that is a member of one is also where that bus is
    std::map<wxString, std::set<wxString>> busesOf;

    for( const auto& [text, name] : names )
    {
        std::vector<wxString> members;

        if( !name.m_labels.empty() && NET_SETTINGS::ParseBusVector( text, nullptr, &members ) )
        {
            for( const wxString& member : members )
                busesOf[member].insert( text );
        }
    }

    for( const auto& [member, buses] : busesOf )
    {
        if( buses.size() < 2 && !names.count( member ) )
            continue;

        for( const wxString& bus : buses )
        {
            const std::set<size_t> at = names.at( bus ).m_labels;
            names[member].m_labels.insert( at.begin(), at.end() );
        }
    }

    // The names joined by power objects in place of entries and ports, and the buses whose members are
    std::set<wxString> byPower;
    std::set<wxString> busesByPower;
    bool               isAgain = false;

    const auto isTop = [&]( size_t aPath )
    {
        return aHierarchy[aPath].size() == 1;
    };

    const auto topOf = [&]( size_t aPath )
    {
        for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
        {
            if( isTop( ii ) && aHierarchy[ii].at( 0 ) == aHierarchy[aPath].at( 0 ) )
                return ii;
        }

        return aPath;
    };

    // true for a global label that is written as a port
    const auto isPortName = [&]( const wxString& aText )
    {
        const NAME& name = names.at( aText );

        return !byPower.count( aText ) && !busesByPower.count( aText ) && name.m_power.empty()
               && name.m_shown.size() < 2 && ( isJoinedByEntries || name.m_labels.size() > 1 );
    };

    // Why a name cannot be joined by power objects, which join it wherever Altium reads the name: nothing where it can.
    // Their stubs are wires of their own, which no port is on
    const auto whyNoPower = [&]( const wxString& aText ) -> wxString
    {
        if( names.at( aText ).m_shown.size() > 1 )
            return wxS( "its name has a variable" );

        if( hasNameInOtherCase( names, aText ) )
            return wxS( "another net has the name in other case" );

        for( size_t index : names.at( aText ).m_labels )
        {
            const SCH_SHEET_PATH& path = aHierarchy[index];
            const SCH_SCREEN*     screen = path.LastScreen();

            if( names.at( aText ).m_sheetPower.count( index )
                || hasOtherNetOfName( *screen->Schematic(), path, aText ) )
            {
                return wxS( "a sheet of it has another net of the name" );
            }

            for( const SCH_ITEM* item : screen->Items() )
            {
                if( item->Type() != SCH_LABEL_T && item->Type() != SCH_HIER_LABEL_T )
                    continue;

                const wxString other = static_cast<const SCH_LABEL_BASE*>( item )->GetText();

                if( other != aText && other.CmpNoCase( aText ) == 0 )
                    return wxS( "another net has the name in other case" );
            }
        }

        return wxString();
    };

    std::set<wxString> reasons; // of the names which cannot be, once each

    // true where the name is joined by power objects from the next round on
    const auto joinByPower = [&]( const wxString& aText )
    {
        if( byPower.count( aText ) || busesByPower.count( aText ) || reasons.count( aText ) )
            return false;

        std::vector<wxString> members;

        if( NET_SETTINGS::ParseBusVector( aText, nullptr, &members ) )
        {
            busesByPower.insert( aText );

            const std::set<size_t> at = names.at( aText ).m_labels;

            for( const wxString& member : members )
            {
                names[member].m_labels.insert( at.begin(), at.end() );
                byPower.insert( member );
            }

            return true;
        }

        if( AltiumIsBusName( aText ) )
        {
            reasons.insert( aText );
            return false;
        }

        byPower.insert( aText );
        return true;
    };

    std::set<const SCH_ITEM*>   onPowerAtTop;
    const std::vector<wxString> reported = m_notKept;
    std::vector<wxString>       refusals; // why names could not be written as power objects

    do
    {
        isAgain = false;
        m_items.clear();
        m_added.clear();
        m_leftOut.clear();
        m_netLabels.clear();
        m_notKept = reported;
        m_notKept.insert( m_notKept.end(), refusals.begin(), refusals.end() );
        onPowerAtTop.clear();
        joinJumpers( aHierarchy );

        for( auto& [text, name] : names )
            name.m_local.clear();

        // those that cannot be joined so go back to what is drawn for them otherwise
        for( auto it = byPower.begin(); it != byPower.end(); )
        {
            const wxString why = whyNoPower( *it );

            if( !why.IsEmpty() )
            {
                reasons.insert( *it );
                refusals.push_back( wxString::Format( wxS( "global net %s (cannot be written as power objects: %s)" ),
                                                      UnescapeString( *it ), why ) );
                it = byPower.erase( it );
                isAgain = true;
                continue;
            }

            ++it;
        }

        // A port on a power object's own wire makes it local, whatever its name: a port of a global label of another
        // name too, so the power net must then cross by entries. The top sheet has no such port: nothing above could
        // match it
        for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
        {
            const SCH_SHEET_PATH& path = aHierarchy[ii];
            const SCH_SCREEN*     screen = path.LastScreen();

            const auto isPort = [&]( const wxString& aText )
            {
                return !isTop( ii ) && isPortName( aText );
            };

            const ALTIUM_SHEET_PIECES    wires( *screen, false );
            std::vector<const SCH_ITEM*> portLabels;

            for( const SCH_ITEM* item : screen->Items().OfType( SCH_HIER_LABEL_T ) )
                portLabels.push_back( item );

            for( const SCH_ITEM* item : screen->Items().OfType( SCH_GLOBAL_LABEL_T ) )
            {
                if( isPort( static_cast<const SCH_GLOBALLABEL*>( item )->GetText() ) )
                    portLabels.push_back( item );
            }

            for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
            {
                const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

                for( const SCH_PIN* pin : symbol->GetPins( &path ) )
                {
                    if( !pin->IsGlobalPower() )
                        continue;

                    if( isOnAWireWith( wires, pin->GetPosition(), portLabels ) )
                        names.at( powerText( *symbol, *pin ) ).m_local.insert( ii );

                    if( !isTop( ii ) )
                        continue;

                    for( const SCH_ITEM* label : screen->Items().OfType( SCH_GLOBAL_LABEL_T ) )
                    {
                        if( isOnAWireWith( wires, pin->GetPosition(), { label } ) )
                            onPowerAtTop.insert( label );
                    }
                }
            }
        }

        m_netLabels = onPowerAtTop;

        std::set<std::pair<SCH_SHEET*, wxString>>  entries; // on a sheet symbol
        std::set<std::pair<SCH_SCREEN*, wxString>> ports;
        std::set<std::pair<SCH_SCREEN*, wxString>> localPorts; // which make a power object local to its sheet
        std::set<std::pair<size_t, wxString>>      powers;     // a power object to draw on a sheet
        std::set<wxString>                         netLabelNames;
        std::set<wxString>                         rootNetLabelNames;

        for( const auto& [text, name] : names )
        {
            std::set<size_t> all = name.m_labels;
            all.insert( name.m_power.begin(), name.m_power.end() );

            // every sheet of the net has its net label and its power object, and no port, which would make that local
            if( byPower.count( text ) )
            {
                netLabelNames.insert( text );

                for( size_t index : name.m_labels )
                {
                    // one which a port on its wire makes the sheet's own joins nothing above or below
                    if( !name.m_power.count( index ) || name.m_local.count( index ) )
                        powers.emplace( index, text );
                }

                m_notKept.push_back(
                        wxString::Format( wxS( "global net %s (written as power objects: a sheet symbol has "
                                               "no room for an entry, or it is on several top-level "
                                               "sheets)" ),
                                          UnescapeString( text ) ) );
                continue;
            }

            // a bus is no power object: its members are, and its own name stays a net label
            if( busesByPower.count( text ) )
            {
                netLabelNames.insert( text );
                continue;
            }

            // Altium keeps a name with a variable as text, the same for every sheet: what reads differently is kept
            // apart
            if( name.m_shown.size() > 1 )
            {
                netLabelNames.insert( text );

                for( size_t index : name.m_power )
                    localPorts.emplace( aHierarchy[index].LastScreen(), text );

                const bool isMet = std::any_of( name.m_shown.begin(), name.m_shown.end(),
                                                [&]( const wxString& aShown )
                                                {
                                                    return names.count( aShown );
                                                } );

                m_notKept.push_back( wxString::Format(
                        wxS( "%s net %s (a name with a variable, which Altium keeps as text: its sheets are "
                             "not joined by it%s)" ),
                        name.m_power.empty() ? wxS( "global" ) : wxS( "power" ), UnescapeString( text ),
                        isMet ? wxS( ", nor to nets of the names it reads" ) : wxS( "" ) ) );
                continue;
            }

            // Power objects are joined by name: a sheet that has the name by a global label alone needs one too
            if( !name.m_power.empty() && name.m_local.empty() )
            {
                netLabelNames.insert( text );

                for( size_t index : name.m_labels )
                {
                    if( !name.m_power.count( index ) )
                        powers.emplace( index, text );
                }

                continue;
            }

            if( all.size() < 2 )
            {
                // where the design has no entry of its own, a port of a name of one sheet would only go unmatched
                if( !isJoinedByEntries )
                    netLabelNames.insert( text );

                continue;
            }

            std::set<size_t> linked = name.m_labels;
            linked.insert( name.m_local.begin(), name.m_local.end() );

            if( linked.empty() )
                continue;

            // The top sheet has no sheet symbol above it for a port to join, and a port would make its power object
            // local
            if( !name.m_power.empty() )
                rootNetLabelNames.insert( text );

            // power objects which no port makes local are joined by name, and one at the top joins them to the entries
            const bool isPowerElsewhere = name.m_power.size() > name.m_local.size()
                                          && std::any_of( name.m_power.begin(), name.m_power.end(),
                                                          [&]( size_t aPath )
                                                          {
                                                              return !linked.count( aPath );
                                                          } );
            const bool isToRoot = !name.m_power.empty();

            // how far down the paths are the same for all of them
            const SCH_SHEET_PATH& first = aHierarchy[*linked.begin()];
            size_t                common = first.size();

            for( size_t index : linked )
            {
                const SCH_SHEET_PATH& path = aHierarchy[index];
                size_t                same = 0;

                while( same < std::min( common, path.size() ) && path.at( same ) == first.at( same ) )
                    same++;

                common = same;
            }

            if( isToRoot )
                common = std::min<size_t>( common, 1 );

            if( common == 0 )
            {
                if( joinByPower( text ) )
                {
                    isAgain = true;
                    continue;
                }

                m_notKept.push_back(
                        wxString::Format( wxS( "global net %s (on several top sheets: Altium does not join "
                                               "them)" ),
                                          UnescapeString( text ) ) );
                continue;
            }

            if( AltiumIsBusName( text ) && text.Contains( wxS( "{" ) ) )
            {
                m_notKept.push_back( wxString::Format( wxS( "global group bus %s (Altium does not join it across "
                                                            "sheets)" ),
                                                       UnescapeString( text ) ) );
                continue;
            }

            for( size_t index : linked )
            {
                SCH_SHEET_PATH path = aHierarchy[index];

                while( path.size() > common )
                {
                    SCH_SHEET* sheet = path.Last();
                    path.pop_back();
                    entries.emplace( sheet, text );
                }
            }

            // the top sheet needs one only where it has none that joins by name already
            const size_t top = topOf( *linked.begin() );

            if( ( isPowerElsewhere || ( isToRoot && name.m_powerSymbol ) )
                && !( name.m_power.count( top ) && !name.m_local.count( top ) ) )
            {
                powers.emplace( top, text );
            }
        }

        for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
        {
            SCH_SCREEN* screen = aHierarchy[ii].LastScreen();

            for( const SCH_ITEM* item : screen->Items().OfType( SCH_GLOBAL_LABEL_T ) )
            {
                const wxString text = static_cast<const SCH_GLOBALLABEL*>( item )->GetText();

                if( netLabelNames.count( text ) || ( isTop( ii ) && rootNetLabelNames.count( text ) ) )
                    m_netLabels.insert( item );
            }
        }

        // A power object of one sheet alone is joined by its name in Altium, as all are, unless a port is on its net
        for( const auto& [text, name] : names )
        {
            for( size_t index : name.m_sheetPower )
            {
                const auto isElsewhere = [&]( size_t aPath )
                {
                    return aPath != index;
                };

                if( std::none_of( name.m_power.begin(), name.m_power.end(), isElsewhere )
                    && std::none_of( name.m_sheetPower.begin(), name.m_sheetPower.end(), isElsewhere )
                    && std::none_of( powers.begin(), powers.end(),
                                     [&]( const auto& aPower )
                                     {
                                         return aPower.second == text && aPower.first != index;
                                     } ) )
                {
                    continue;
                }

                SCH_SCREEN* screen = aHierarchy[index].LastScreen();

                if( name.m_labels.count( index ) || name.m_power.count( index ) )
                {
                    m_notKept.push_back( wxString::Format( wxS( "power net %s of the sheet %s (which has a net of that "
                                                                "name for the whole design: Altium joins them)" ),
                                                           UnescapeString( text ), screen->GetFileName() ) );
                    continue;
                }

                localPorts.emplace( screen, text );
            }
        }

        // the screen each sheet symbol is drawn on
        std::map<SCH_SHEET*, SCH_SCREEN*> drawnOn;
        std::map<SCH_SCREEN*, size_t>     pathOf;

        for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
        {
            SCH_SCREEN* screen = aHierarchy[ii].LastScreen();
            pathOf.try_emplace( screen, ii );

            for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
                drawnOn[static_cast<SCH_SHEET*>( item )] = screen;
        }

        const auto drawing = [&]( const SCH_SCREEN* aScreen )
        {
            return ALTIUM_DRAWING( *aScreen, AddedTo( *aScreen ) );
        };

        const auto line = [&]( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd, bool aIsBus )
        {
            auto wire = std::make_unique<SCH_LINE>( aStart, aIsBus ? LAYER_BUS : LAYER_WIRE );
            wire->SetEndPoint( aEnd );
            wire->SetParent( aScreen );
            add( *aScreen, std::move( wire ) );
        };

        const auto label = [&]( SCH_SCREEN* aScreen, const VECTOR2I& aAt, const wxString& aText )
        {
            auto netLabel = std::make_unique<SCH_LABEL>( aAt, aText );
            netLabel->SetSpinStyle( SPIN_STYLE::RIGHT );
            netLabel->SetParent( aScreen );
            add( *aScreen, std::move( netLabel ) );
        };

        // A stub's net labels join in Altium whatever net label of their names the sheet has: a sheet that has one on
        // another net gets no stub
        std::map<std::pair<const SCH_SCREEN*, wxString>, bool> refused;

        const auto isRefused = [&]( SCH_SCREEN* aScreen, const wxString& aText )
        {
            auto [found, isFirst] = refused.emplace( std::make_pair( aScreen, aText ), false );

            if( isFirst )
            {
                const auto name = names.find( aText );
                const bool isSheetPower =
                        name != names.end()
                        && std::any_of( name->second.m_sheetPower.begin(), name->second.m_sheetPower.end(),
                                        [&]( size_t aPath )
                                        {
                                            return aHierarchy[aPath].LastScreen() == aScreen;
                                        } );

                if( isSheetPower
                    || hasOtherNetOfName( *aScreen->Schematic(), aHierarchy[pathOf.at( aScreen )], aText ) )
                {
                    found->second = true;
                    m_notKept.push_back(
                            wxString::Format( wxS( "global net %s (not joined on the sheet %s, which has a "
                                                   "label of that name on another net)" ),
                                              UnescapeString( aText ), aScreen->GetFileName() ) );
                }
            }

            return found->second;
        };

        // true where the entry a sheet symbol has is wired to the net of the name
        const auto isWired = [&]( SCH_SCREEN* aScreen, const SCH_SHEET& aSheet, const wxString& aText )
        {
            const SHEET_NETS nets( *aScreen, aHierarchy[pathOf.at( aScreen )], AltiumIsBusName( aText ) );

            return std::any_of( aSheet.GetPins().begin(), aSheet.GetPins().end(),
                                [&]( const SCH_SHEET_PIN* aPin )
                                {
                                    return aPin->GetText() == aText
                                           && nets.IsOfGlobalNameAt( aPin->GetPosition(), aText );
                                } );
        };

        // in an order that is the design's, not that of addresses in memory
        const auto ordered = [&]( const auto& aSet, const auto& aKey )
        {
            std::vector sorted( aSet.begin(), aSet.end() );
            std::sort( sorted.begin(), sorted.end(),
                       [&]( const auto& aFirst, const auto& aSecond )
                       {
                           return std::make_pair( aKey( aFirst.first ), aFirst.second )
                                  < std::make_pair( aKey( aSecond.first ), aSecond.second );
                       } );
            return sorted;
        };

        const auto sheetKey = []( const SCH_SHEET* aSheet )
        {
            return aSheet->m_Uuid.AsString();
        };

        const auto screenKey = [&]( SCH_SCREEN* aScreen )
        {
            return pathOf.at( aScreen );
        };

        for( const auto& [sheet, text] : ordered( entries, sheetKey ) )
        {
            SCH_SCREEN* screen = drawnOn.at( sheet );

            SCH_SCREEN* child = sheet->GetScreen();

            if( sheet->HasPin( text ) )
            {
                if( isWired( screen, *sheet, text ) )
                {
                    ports.emplace( child, text );
                }
                else
                {
                    m_notKept.push_back(
                            wxString::Format( wxS( "global net %s (the sheet %s has an entry of that name on "
                                                   "another net)" ),
                                              UnescapeString( text ), sheet->GetName() ) );
                }

                continue;
            }

            if( isRefused( screen, text ) || isRefused( child, text ) )
                continue;

            const bool isBus = AltiumIsBusName( text );
            const int  length = lengthOf( UnescapeString( text ) );
            bool       isPlaced = false;

            for( SHEET_SIDE side : { SHEET_SIDE::LEFT, SHEET_SIDE::RIGHT } )
            {
                const bool isLeft = side == SHEET_SIDE::LEFT;
                const int  x = sheet->GetPosition().x + ( isLeft ? 0 : sheet->GetSize().x );
                const int  way = isLeft ? -1 : 1;

                for( int down = STEP; !isPlaced && down <= sheet->GetSize().y - STEP; down += STEP )
                {
                    const VECTOR2I                    at( x, sheet->GetPosition().y + down );
                    const VECTOR2I                    end( x + way * length, at.y );
                    const ALTIUM_DRAWING              sheetDrawing = drawing( screen );
                    const std::vector<SCH_SHEET_PIN*> pins = sheetDrawing.PinsOf( *sheet );

                    if( std::any_of( pins.begin(), pins.end(),
                                     [&]( const SCH_SHEET_PIN* aPin )
                                     {
                                         return aPin->GetSide() == side
                                                && std::abs( aPin->GetPosition().y - at.y ) < STEP;
                                     } ) )
                    {
                        continue;
                    }

                    // the wire and the label above it, clear of the symbol's own edge; the wire's ends and all between
                    // them are looked at exactly, as Altium joins an end to what it lies on
                    BOX2I area( VECTOR2I( std::min( at.x, end.x ), at.y - STEP * 8 / 10 ), VECTOR2I( length, STEP ) );
                    area.Inflate( -schIUScale.MilsToIU( 10 ) );

                    if( !isFree( sheetDrawing, area, sheet ) || isTouched( sheetDrawing, at, end, sheet ) )
                        continue;

                    auto pin = std::make_unique<SCH_SHEET_PIN>( sheet, at, text );
                    pin->SetSide( side );
                    pin->SetPosition( at );
                    // of no direction: Altium reports ports and entries of one net that differ in it, or are all inputs
                    pin->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
                    add( *screen, std::move( pin ) );

                    line( screen, at, end, isBus );
                    label( screen, isLeft ? end : at + VECTOR2I( STEP, 0 ), text );
                    ports.emplace( child, text );
                    isPlaced = true;
                }

                if( isPlaced )
                    break;
            }

            if( !isPlaced && joinByPower( text ) )
            {
                isAgain = true;
            }
            else if( !isPlaced )
            {
                m_notKept.push_back( wxString::Format( wxS( "global net %s (no room for an entry on the sheet symbol "
                                                            "%s: Altium does not join it there)" ),
                                                       UnescapeString( text ), sheet->GetName() ) );
            }
        }

        for( const auto& [screen, text] : ordered( ports, screenKey ) )
        {
            // a label of the sheet that is written as a port is the port
            bool isThere = false;

            for( KICAD_T type : { SCH_HIER_LABEL_T, SCH_GLOBAL_LABEL_T } )
            {
                for( const SCH_ITEM* item : screen->Items().OfType( type ) )
                {
                    isThere = isThere
                              || ( !m_netLabels.count( item )
                                   && static_cast<const SCH_LABEL_BASE*>( item )->GetText() == text );
                }
            }

            // the labels of the sheet are on the net of a power object of the sheet alone
            if( isThere || isRefused( screen, text ) )
                continue;

            const int                     length = lengthOf( UnescapeString( text ) );
            const std::optional<VECTOR2I> room = findRoom( drawing( screen ), VECTOR2I( 2 * length, STEP ) );

            if( !room )
            {
                isAgain = joinByPower( text ) || isAgain;

                m_notKept.push_back( wxString::Format( wxS( "global net %s (no room for a port on the sheet %s)" ),
                                                       UnescapeString( text ), screen->GetFileName() ) );
                continue;
            }

            const VECTOR2I start( room->x, room->y + STEP );
            const VECTOR2I end( start.x + length, start.y );

            line( screen, start, end, AltiumIsBusName( text ) );
            label( screen, start, text );

            auto port = std::make_unique<SCH_HIERLABEL>( end, text );
            port->SetSpinStyle( SPIN_STYLE::RIGHT );
            port->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
            port->SetParent( screen );
            add( *screen, std::move( port ) );
        }

        // A power object which is its sheet's own has a port on its own wire, at the end of a short one drawn from it
        // or, with no room for that, at its connection point. One for a name on a sheet is enough
        for( const auto& [screen, text] : ordered( localPorts, screenKey ) )
        {
            struct OBJECT
            {
                VECTOR2I          m_at;
                const SCH_SYMBOL* m_symbol; // null for a hidden pin of a part
            };

            std::vector<OBJECT> objects;

            for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
            {
                const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );

                for( const SCH_PIN* pin : symbol->GetPins( &aHierarchy[pathOf.at( screen )] ) )
                {
                    if( ( pin->IsGlobalPower() || pin->IsLocalPower() ) && powerText( *symbol, *pin ) == text )
                        objects.push_back( { pin->GetPosition(), symbol->IsPower() ? symbol : nullptr } );
                }
            }

            std::sort( objects.begin(), objects.end(),
                       []( const OBJECT& aFirst, const OBJECT& aSecond )
                       {
                           return std::make_pair( aFirst.m_at.x, aFirst.m_at.y )
                                  < std::make_pair( aSecond.m_at.x, aSecond.m_at.y );
                       } );

            const ALTIUM_DRAWING         sheetDrawing = drawing( screen );
            const ALTIUM_SHEET_PIECES    wires( sheetDrawing, false );
            std::vector<const SCH_ITEM*> portLabels;

            for( const SCH_ITEM* item : sheetDrawing.OfType( SCH_HIER_LABEL_T ) )
                portLabels.push_back( item );

            for( const SCH_ITEM* item : sheetDrawing.OfType( SCH_GLOBAL_LABEL_T ) )
            {
                if( !m_netLabels.count( item ) )
                    portLabels.push_back( item );
            }

            if( objects.empty()
                || std::any_of( objects.begin(), objects.end(),
                                [&]( const OBJECT& aObject )
                                {
                                    return isOnAWireWith( wires, aObject.m_at, portLabels );
                                } ) )
            {
                continue;
            }

            const VECTOR2D page = screen->GetPageSettings().GetSizeIU( schIUScale.IU_PER_MILS );
            const int      length = lengthOf( UnescapeString( text ) );
            VECTOR2I       at = objects.front().m_at;
            VECTOR2I       end = at;
            SPIN_STYLE     spin = SPIN_STYLE::RIGHT;
            bool           isPlaced = false;

            for( const OBJECT& object : objects )
            {
                for( const auto& [way, turned] : { std::make_pair( VECTOR2I( 1, 0 ), SPIN_STYLE::RIGHT ),
                                                   std::make_pair( VECTOR2I( -1, 0 ), SPIN_STYLE::LEFT ),
                                                   std::make_pair( VECTOR2I( 0, -1 ), SPIN_STYLE::UP ),
                                                   std::make_pair( VECTOR2I( 0, 1 ), SPIN_STYLE::BOTTOM ) } )
                {
                    const VECTOR2I portAt = object.m_at + way * ( 2 * STEP );
                    const VECTOR2I farEnd = portAt + way * length;
                    const VECTOR2I half( std::abs( way.y ) * STEP / 2, std::abs( way.x ) * STEP / 2 );

                    BOX2I area( portAt - half, farEnd + half - ( portAt - half ) );
                    area.Normalize();
                    area.Inflate( -schIUScale.MilsToIU( 10 ) );

                    if( farEnd.x < 0 || farEnd.y < 0 || farEnd.x > page.x || farEnd.y > page.y
                        || !isFree( sheetDrawing, area, object.m_symbol )
                        || isTouched( sheetDrawing, object.m_at + way * ( STEP / 2 ), farEnd, object.m_symbol ) )
                    {
                        continue;
                    }

                    at = object.m_at;
                    end = portAt;
                    spin = turned;
                    isPlaced = true;
                    break;
                }

                if( isPlaced )
                    break;
            }

            if( isPlaced )
                line( screen, at, end, false );

            auto port = std::make_unique<SCH_HIERLABEL>( end, text );
            port->SetSpinStyle( spin );
            port->SetShape( LABEL_FLAG_SHAPE::L_UNSPECIFIED );
            port->SetParent( screen );
            add( *screen, std::move( port ) );
        }

        for( const auto& [index, text] : powers )
        {
            SCH_SCREEN*       screen = aHierarchy[index].LastScreen();
            const SCH_SYMBOL* symbol = names.at( text ).m_powerSymbol;
            const bool        isBar = byPower.count( text );
            const int         length = lengthOf( UnescapeString( text ) );

            // a sheet used more than once has its one power object
            if( pathOf.at( screen ) != index || isRefused( screen, text ) )
                continue;

            const std::optional<VECTOR2I> room = findRoom( drawing( screen ), VECTOR2I( 2 * length, 4 * STEP ) );

            if( !room || ( !symbol && !isBar ) )
            {
                m_notKept.push_back( wxString::Format( wxS( "power net %s (its power objects are not all joined in "
                                                            "Altium)" ),
                                                       UnescapeString( text ) ) );
                continue;
            }

            const VECTOR2I start( room->x, room->y + 2 * STEP );
            const VECTOR2I end( start.x + length, start.y );

            line( screen, start, end, false );
            label( screen, start, text );

            auto copy = isBar ? barPowerObject( text, aHierarchy[index] ) : std::make_unique<SCH_SYMBOL>( *symbol );
            copy->SetParent( screen );
            copy->SetPosition( end );
            add( *screen, std::move( copy ) );
        }

    } while( isAgain );

    giveRangedEntriesBuses( aHierarchy );
    reportCutNets( aHierarchy );
}
