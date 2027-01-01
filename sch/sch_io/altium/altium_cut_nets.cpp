/*
 * This program source code file is part of Kictium, a free EDA CAD application.
 *
 * Copyright (C) 2027 Jonny Reckless
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "altium_cut_nets.h"

#include "altium_sheet_links.h"
#include "altium_sheet_nets.h"

#include <connectivity/conn_bus.h>
#include <connectivity/conn_facade.h>
#include <schematic.h>
#include <sch_label.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <string_utils.h>

#include <algorithm>
#include <map>
#include <numeric>
#include <set>
#include <tuple>


namespace
{
/// Nodes joined into nets: a piece of a sheet's wires or buses, a name on a sheet, or a power name of the design
class JOINED
{
public:
    enum KIND
    {
        WIRE,
        BUS,
        NAME,
        CONNECTOR, // the ports and sheet entries of a name, which are of the sheet below
        POWER
    };

    int Node( size_t aSheet, KIND aKind, int aPiece, const wxString& aName = wxString() )
    {
        auto [found, isFirst] = m_nodes.try_emplace( std::make_tuple( aSheet, aKind, aPiece, aName ),
                                                     static_cast<int>( m_parents.size() ) );

        if( isFirst )
            m_parents.push_back( found->second );

        return found->second;
    }

    int Find( int aNode )
    {
        while( m_parents[aNode] != aNode )
        {
            m_parents[aNode] = m_parents[m_parents[aNode]];
            aNode = m_parents[aNode];
        }

        return aNode;
    }

    void Join( int aFirst, int aSecond ) { m_parents[Find( aFirst )] = Find( aSecond ); }

private:
    std::map<std::tuple<size_t, KIND, int, wxString>, int> m_nodes;
    std::vector<int>                                       m_parents;
};


wxString textOf( const SCH_ITEM* aName )
{
    return UnescapeString( dynamic_cast<const EDA_TEXT*>( aName )->GetText() );
}
} // namespace


std::vector<wxString> AltiumCutNets( const SCH_SHEET_LIST& aHierarchy, const SCHEMATIC& aSchematic,
                                     const ALTIUM_SHEET_LINKS& aLinks )
{
    SCH_CONNECTIVITY::BUS_ALIASES aliases;

    for( const std::shared_ptr<BUS_ALIAS>& alias : aSchematic.GetAllBusAliases() )
    {
        if( alias )
            aliases.insert_or_assign( alias->GetName(), alias->Members() );
    }

    const auto membersOf = [&]( const wxString& aText )
    {
        std::vector<wxString> members;

        if( const auto schema = SCH_CONNECTIVITY::BUS_SCHEMA::Parse( aText, aliases ) )
        {
            for( const SCH_CONNECTIVITY::BUS_SCHEMA::LEAF& leaf : schema->leaves )
                members.push_back( UnescapeString( leaf.name ) );
        }

        return members;
    };

    const bool           isFlat = aHierarchy.size() < 2;
    ALTIUM_HARNESS_TYPES harnessTypes;
    JOINED               joined;

    std::vector<std::pair<int, int>>                            crossings; // of a port or entry with its sheet
    std::vector<std::pair<int, wxString>>                       unportedPower;
    std::map<std::pair<wxString, wxString>, int>                pinNodes; // by reference and number
    std::map<wxString, std::set<std::pair<wxString, wxString>>> nets;

    // a port or sheet entry of a signal harness, on a piece of its sheet
    struct HARNESS_END
    {
        size_t   m_sheet;
        int      m_piece;
        size_t   m_below;
        wxString m_name;
    };

    std::vector<HARNESS_END> harnessEnds;

    // the net labels which name a signal harness line: Altium takes the lines of one name for one harness
    struct HARNESS_LINE
    {
        size_t   m_sheet;
        int      m_piece;
        wxString m_name;
    };

    std::vector<HARNESS_LINE> harnessLines;
    std::set<wxString>        harnessEntries; // of the connectors of all sheets

    for( size_t ii = 0; ii < aHierarchy.size(); ii++ )
    {
        const SCH_SHEET_PATH& path = aHierarchy[ii];
        const SCH_SCREEN*     screen = path.LastScreen();
        const ALTIUM_DRAWING  drawing( *screen, aLinks.AddedTo( *screen ), aLinks.LeftOutOf( *screen ) );

        std::vector<const SCH_ITEM*> portLabels;

        for( const SCH_ITEM* item : drawing.OfType( SCH_HIER_LABEL_T ) )
            portLabels.push_back( item );

        std::vector<const SCH_ITEM*> netLabels;

        for( const SCH_ITEM* item : drawing.OfType( SCH_LABEL_T ) )
            netLabels.push_back( item );

        for( const SCH_ITEM* item : drawing.OfType( SCH_GLOBAL_LABEL_T ) )
        {
            if( isFlat || aLinks.NetLabels().count( item ) )
                netLabels.push_back( item );
            else
                portLabels.push_back( item );
        }

        const ALTIUM_SHEET_HARNESSES harnesses = AltiumSheetHarnesses( drawing, aSchematic, portLabels, harnessTypes );
        const ALTIUM_SHEET_PIECES    wires( drawing, false );
        const ALTIUM_SHEET_PIECES    buses( drawing, true );

        const auto wire = [&]( int aPiece )
        {
            return joined.Node( ii, JOINED::WIRE, aPiece );
        };

        const auto named = [&]( const wxString& aName )
        {
            return joined.Node( ii, JOINED::NAME, 0, aName );
        };

        // A name is a bus's by its text, but one that lies on a wire is the wire's, whatever it reads
        const auto isBusAt = [&]( const wxString& aText, const VECTOR2I& aAt )
        {
            const int piece = wires.PieceAt( aAt );

            return AltiumIsBusName( aText ) && ( piece < 0 || wires.LinesOf( piece ).empty() );
        };

        // what is on each piece of the buses: its net labels, and how many names in all
        std::map<int, std::vector<wxString>> busLabels;
        std::map<int, int>                   busNames;

        for( const SCH_ITEM* name : buses.Names() )
        {
            if( AltiumIsBusName( textOf( name ) ) && !harnesses.m_names.count( name ) )
                busNames[buses.PieceOf( name )]++;
        }

        for( const SCH_ITEM* label : netLabels )
        {
            const wxString text = textOf( label );

            if( const auto harness = harnesses.m_names.find( label ); harness != harnesses.m_names.end() )
            {
                harnessLines.push_back( { ii, buses.PieceOf( label ), UnescapeString( harness->second.m_name ) } );
                continue;
            }

            if( !isBusAt( text, label->GetPosition() ) )
            {
                joined.Join( wire( wires.PieceOf( label ) ), named( text ) );
                continue;
            }

            const int                   piece = buses.PieceOf( label );
            const std::vector<wxString> members = membersOf( text );

            busLabels[piece].push_back( text );

            // a bus net label gives the nets on the piece the names of its members, one by one
            for( size_t member = 0; member < members.size(); member++ )
            {
                joined.Join( joined.Node( ii, JOINED::BUS, piece, wxString::Format( wxS( "%zu" ), member ) ),
                             named( members[member] ) );
            }
        }

        // a port or sheet entry, and the nets it takes to the sheet above or below
        const auto connect = [&]( const SCH_ITEM* aConnector, size_t aBelow )
        {
            const auto     harness = harnesses.m_names.find( aConnector );
            const wxString text = textOf( aConnector );

            if( harness != harnesses.m_names.end() )
            {
                const int      piece = buses.PieceOf( aConnector );
                const wxString name = UnescapeString( harness->second.m_name );

                harnessEnds.push_back( { ii, piece, aBelow, name } );
                return;
            }

            if( !isBusAt( text, aConnector->GetPosition() ) )
            {
                crossings.emplace_back( wire( wires.PieceOf( aConnector ) ),
                                        joined.Node( aBelow, JOINED::CONNECTOR, 0, text ) );
                return;
            }

            const int    piece = buses.PieceOf( aConnector );
            const size_t count = membersOf( text ).size();

            for( size_t member = 0; member < count; member++ )
            {
                const wxString number = wxString::Format( wxS( "%zu" ), member );
                const int      node = joined.Node( aBelow, JOINED::CONNECTOR, 0, text + wxS( "\n" ) + number );

                // a port or entry on no bus with another name joins no member
                if( busLabels.count( piece ) || busNames[piece] > 1 )
                    crossings.emplace_back( joined.Node( ii, JOINED::BUS, piece, number ), node );
            }
        };

        for( const ALTIUM_JOIN_LABEL& label : harnesses.m_joinLabels )
        {
            const wxString             text = UnescapeString( label.m_text );
            const bool                 isBus = isBusAt( text, label.m_position );
            const ALTIUM_SHEET_PIECES& pieces = isBus ? buses : wires;

            // on what it lies on; one with a short bus of its own is on the port that the bus is drawn for
            int piece = label.m_busStart ? -1 : pieces.PieceAt( label.m_position );

            if( piece < 0 )
                piece = pieces.PieceOf( label.m_port );

            if( !isBus )
            {
                joined.Join( wire( piece ), named( text ) );
                continue;
            }

            const std::vector<wxString> members = membersOf( text );

            busLabels[piece].push_back( text );

            for( size_t member = 0; member < members.size(); member++ )
            {
                joined.Join( joined.Node( ii, JOINED::BUS, piece, wxString::Format( wxS( "%zu" ), member ) ),
                             named( members[member] ) );
            }
        }

        // a harness connector takes each net of its entries to the harness line, which is a piece of the buses
        for( const ALTIUM_HARNESS_CONNECTOR& connector : harnesses.m_connectors )
        {
            int piece = -1;

            for( const VECTOR2I& point : connector.m_line )
                piece = piece >= 0 ? piece : buses.PieceAt( point );

            for( size_t entry = 0; entry < connector.m_entries.size(); entry++ )
            {
                harnessEntries.insert( UnescapeString( connector.m_entries[entry] ) );
                for( const wxString& net : connector.m_netNames[entry] )
                {
                    joined.Join( joined.Node( ii, JOINED::BUS, piece, UnescapeString( connector.m_entries[entry] ) ),
                                 named( UnescapeString( net ) ) );
                }
            }
        }

        for( const SCH_ITEM* port : portLabels )
            connect( port, ii );

        // The sheet symbols, with the entries drawn for Altium alone
        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            const SCH_SHEET* sheet = static_cast<const SCH_SHEET*>( item );
            SCH_SHEET_PATH   below = path;
            below.push_back( const_cast<SCH_SHEET*>( sheet ) );

            const auto found = std::find( aHierarchy.begin(), aHierarchy.end(), below );

            if( found == aHierarchy.end() )
                continue;

            for( const SCH_SHEET_PIN* pin : drawing.PinsOf( *sheet ) )
                connect( pin, found - aHierarchy.begin() );
        }

        struct POWER
        {
            int      m_node;
            int      m_piece;
            wxString m_name;
        };

        std::vector<POWER> power;

        for( const SCH_ITEM* item : drawing.OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );
            const wxString    reference = symbol->GetRef( &path );
            const bool        isDesigns = screen->CheckIfOnDrawList( item );

            for( const SCH_PIN* pin : symbol->GetPins( isDesigns ? &path : nullptr ) )
            {
                const int piece = wires.PieceAt( pin->GetPosition() );

                // a pin on nothing is a net of its own
                const int node = piece >= 0 ? wire( piece )
                                            : joined.Node( ii, JOINED::WIRE, -1,
                                                           wxString::Format( wxS( "%d %d" ), pin->GetPosition().x,
                                                                             pin->GetPosition().y ) );

                // a power object, or the one written at a hidden power pin of a part
                if( ( symbol->IsPower() && pin->IsPower() ) || ( !symbol->IsPower() && pin->IsGlobalPower() ) )
                {
                    const wxString name =
                            symbol->IsPower() ? symbol->GetField( FIELD_T::VALUE )->GetText() : pin->GetShownName();
                    joined.Join( node, named( UnescapeString( name ) ) );
                    power.push_back( { node, piece, UnescapeString( name ) } );
                }

                // a part with no number of its own cannot be told from another: its pins are not compared
                if( !isDesigns || reference.StartsWith( wxS( "#" ) ) || reference.Contains( wxS( "?" ) ) )
                    continue;

                const std::pair<wxString, wxString> key( reference, pin->GetNumber() );
                auto [found, isFirst] = pinNodes.emplace( key, node );

                if( !isFirst )
                    joined.Join( found->second, node );

                if( const auto connection = aSchematic.Connectivity().Connection( pin->m_Uuid, path.Path() ) )
                    nets[connection->Name()].insert( key );
            }
        }

        // a port on the wire of a power object makes its name the sheet's own; the others join by name across sheets
        std::set<wxString> own;

        for( const POWER& object : power )
        {
            if( object.m_piece >= 0
                && std::any_of( portLabels.begin(), portLabels.end(),
                                [&]( const SCH_ITEM* aPort )
                                {
                                    return wires.PieceOf( aPort ) == object.m_piece;
                                } ) )
            {
                own.insert( object.m_name );
            }
        }

        for( const POWER& object : power )
        {
            if( !own.count( object.m_name ) )
                unportedPower.emplace_back( object.m_node, object.m_name );
        }
    }

    for( const auto& [node, name] : unportedPower )
        joined.Join( node, joined.Node( 0, JOINED::POWER, 0, name ) );

    for( const HARNESS_END& end : harnessEnds )
    {
        for( const wxString& entry : harnessEntries )
        {
            crossings.emplace_back(
                    joined.Node( end.m_sheet, JOINED::BUS, end.m_piece, entry ),
                    joined.Node( end.m_below, JOINED::CONNECTOR, 0, end.m_name + wxS( "\n" ) + entry ) );
        }
    }

    // a line with no connector has the entries too, through a line of its name which has one
    for( const HARNESS_LINE& line : harnessLines )
    {
        for( const wxString& entry : harnessEntries )
        {
            joined.Join( joined.Node( line.m_sheet, JOINED::BUS, line.m_piece, entry ),
                         joined.Node( line.m_sheet, JOINED::NAME, 0, line.m_name + wxS( "." ) + entry ) );
        }
    }

    for( const auto& [node, connector] : crossings )
        joined.Join( node, connector );

    std::vector<wxString> cut;

    for( const auto& [name, pins] : nets )
    {
        std::set<int> parts;

        for( const std::pair<wxString, wxString>& pin : pins )
            parts.insert( joined.Find( pinNodes.at( pin ) ) );

        if( parts.size() > 1 )
        {
            cut.push_back(
                    wxString::Format( wxS( "net %s (Altium does not join all its pins)" ), UnescapeString( name ) ) );
        }
    }

    return cut;
}
