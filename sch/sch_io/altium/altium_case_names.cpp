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


#include "altium_case_names.h"

#include <algorithm>
#include <numeric>
#include <optional>
#include <set>

#include <bus_alias.h>
#include <connection_graph.h>
#include <project/net_settings.h>
#include <sch_connection.h>
#include <sch_field.h>
#include <sch_label.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <string_utils.h>
#include <wx/log.h>


namespace
{
/// Which of the nets that meet keeps its name, the first of these that one of them is named by
enum RANK
{
    FIXED, ///< not renamed: a net which is a member of a bus, or one a part's hidden power pin names
    POWER,
    PORT,
    GLOBAL,
    LABEL
};


/// One place where a net has a name
struct NAMED
{
    SCH_ITEM*      m_item; ///< a label or sheet pin, or the symbol of a power object
    EDA_TEXT*      m_text; ///< what names the net there, null where that cannot be changed
    SCH_SHEET_PATH m_sheet;
    wxString       m_name; ///< as it is written there
    wxString       m_net;  ///< KiCad's name of the net, empty for a bus
    RANK           m_rank;
    bool           m_isGlobal;
    int            m_child = -1;          ///< for a sheet pin, the index of a label below it
    bool           m_isHiddenPin = false; ///< a part's hidden power pin, which has the name
};


/// Sets of numbers which are joined
class JOINED
{
public:
    explicit JOINED( size_t aSize ) :
            m_parents( aSize )
    {
        std::iota( m_parents.begin(), m_parents.end(), 0 );
    }

    size_t Of( size_t aItem )
    {
        while( m_parents[aItem] != aItem )
            aItem = m_parents[aItem] = m_parents[m_parents[aItem]];

        return aItem;
    }

    void Join( size_t aFirst, size_t aSecond ) { m_parents[Of( aFirst )] = Of( aSecond ); }

private:
    std::vector<size_t> m_parents;
};


/// A net at one of the places which name it
struct CLAIM
{
    size_t   m_place; ///< in the list of NAMED
    wxString m_stem;  ///< the name there, which a suffix goes after
    wxString m_net;   ///< what is a net of its own
    RANK     m_rank;
};


/// The nets which meet, each after the first of them, which keeps its name
struct MEETINGS
{
    std::vector<std::pair<wxString, wxString>> m_all;
    std::vector<std::pair<wxString, wxString>> m_stuck; ///< of which neither can be renamed
};


/**
 * The suffix each claim is to have, empty for those which keep their names.  Claims meet where their names are alike
 * but for case, on one sheet, or anywhere where both are global, or through a sheet pin and the label below it.
 */
std::vector<wxString> suffixes( const std::vector<CLAIM>& aClaims, const std::vector<NAMED>& aPlaces,
                                std::set<wxString>& aTaken, MEETINGS& aMeetings )
{
    JOINED                                          joined( aClaims.size() );
    std::map<std::pair<wxString, wxString>, size_t> onSheet;
    std::map<std::pair<wxString, wxString>, size_t> ofNet;
    std::map<wxString, size_t>                      global;
    std::map<std::pair<size_t, wxString>, size_t>   atPlace;

    for( size_t ii = 0; ii < aClaims.size(); ii++ )
    {
        const CLAIM&   claim = aClaims[ii];
        const NAMED&   place = aPlaces[claim.m_place];
        const wxString key = claim.m_stem.Upper();

        joined.Join( ii, onSheet.try_emplace( { place.m_sheet.PathAsString(), key }, ii ).first->second );

        // a net which crosses sheets has one name on all of them, so the sheets where it meets others are one matter
        joined.Join( ii, ofNet.try_emplace( { claim.m_net, key }, ii ).first->second );

        if( place.m_isGlobal )
            joined.Join( ii, global.try_emplace( key, ii ).first->second );

        atPlace.try_emplace( { claim.m_place, key }, ii );
    }

    for( size_t ii = 0; ii < aClaims.size(); ii++ )
    {
        const int child = aPlaces[aClaims[ii].m_place].m_child;

        if( child < 0 )
            continue;

        if( auto below = atPlace.find( { child, aClaims[ii].m_stem.Upper() } ); below != atPlace.end() )
            joined.Join( ii, below->second );
    }

    // of each set that meets, its nets with the best rank of each
    std::map<size_t, std::map<wxString, RANK>> meeting;

    for( size_t ii = 0; ii < aClaims.size(); ii++ )
    {
        auto [net, isNew] = meeting[joined.Of( ii )].try_emplace( aClaims[ii].m_net, aClaims[ii].m_rank );
        net->second = std::min( net->second, aClaims[ii].m_rank );
    }

    std::map<std::pair<size_t, wxString>, wxString> given;

    // in the order of the claims, which is the design's
    std::set<size_t> done;

    for( size_t ii = 0; ii < aClaims.size(); ii++ )
    {
        const size_t set = joined.Of( ii );

        if( !done.insert( set ).second || meeting[set].size() < 2 )
            continue;

        std::vector<std::pair<RANK, wxString>> nets;

        for( const auto& [net, rank] : meeting[set] )
            nets.emplace_back( rank, net );

        std::sort( nets.begin(), nets.end() );

        int number = 2;

        for( size_t jj = 1; jj < nets.size(); jj++ )
        {
            aMeetings.m_all.emplace_back( nets[0].second, nets[jj].second );

            if( nets[jj].first == FIXED )
            {
                aMeetings.m_stuck.emplace_back( nets[0].second, nets[jj].second );
                continue;
            }

            std::vector<wxString> stems;

            for( size_t kk = 0; kk < aClaims.size(); kk++ )
            {
                if( joined.Of( kk ) == set && aClaims[kk].m_net == nets[jj].second )
                    stems.push_back( aClaims[kk].m_stem );
            }

            wxString suffix;

            do
            {
                suffix = wxString::Format( wxS( "_%d" ), number++ );
            } while( std::ranges::any_of( stems,
                                          [&]( const wxString& aStem )
                                          {
                                              return aTaken.count( ( aStem + suffix ).Upper() ) > 0;
                                          } ) );

            for( const wxString& stem : stems )
                aTaken.insert( ( stem + suffix ).Upper() );

            given[{ set, nets[jj].second }] = suffix;
        }
    }

    std::vector<wxString> result( aClaims.size() );

    for( size_t ii = 0; ii < aClaims.size(); ii++ )
    {
        if( auto found = given.find( { joined.Of( ii ), aClaims[ii].m_net } ); found != given.end() )
            result[ii] = found->second;
    }

    return result;
}


wxString netNameOf( const SCH_ITEM& aItem, const SCH_SHEET_PATH& aSheet )
{
    const SCH_CONNECTION* connection = aItem.Connection( &aSheet );

    return connection && !connection->IsBus() ? connection->Name() : wxString();
}


/// Every place where the design names a net or a bus
std::vector<NAMED> namedPlaces( const SCH_SHEET_LIST& aHierarchy )
{
    std::vector<NAMED>                              places;
    std::map<std::pair<wxString, wxString>, size_t> portsBelow; // by sheet path and name

    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        std::vector<SCH_ITEM*> items;

        for( SCH_ITEM* item : path.LastScreen()->Items() )
            items.push_back( item );

        // in an order that is the design's, not that of addresses in memory
        std::sort( items.begin(), items.end(),
                   []( const SCH_ITEM* aFirst, const SCH_ITEM* aSecond )
                   {
                       return aFirst->m_Uuid < aSecond->m_Uuid;
                   } );

        for( SCH_ITEM* item : items )
        {
            switch( item->Type() )
            {
            case SCH_LABEL_T:
            case SCH_GLOBAL_LABEL_T:
            case SCH_HIER_LABEL_T:
            {
                SCH_LABEL_BASE* label = static_cast<SCH_LABEL_BASE*>( item );
                const bool      isGlobal = item->Type() == SCH_GLOBAL_LABEL_T;
                const RANK      rank = item->Type() == SCH_HIER_LABEL_T ? PORT : isGlobal ? GLOBAL : LABEL;

                if( item->Type() == SCH_HIER_LABEL_T )
                    portsBelow.try_emplace( { path.PathAsString(), label->GetText() }, places.size() );

                places.push_back( { item, label, path, label->GetText(), netNameOf( *item, path ), rank, isGlobal } );
                break;
            }

            case SCH_SYMBOL_T:
            {
                SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

                for( SCH_PIN* pin : symbol->GetPins( &path ) )
                {
                    if( !pin->IsGlobalPower() && !pin->IsLocalPower() )
                        continue;

                    // a hidden power pin of a part has the pin's name, which is the part's own
                    SCH_FIELD*     value = symbol->IsPower() ? symbol->GetField( FIELD_T::VALUE ) : nullptr;
                    const wxString name = value ? value->GetText() : pin->GetShownName();

                    places.push_back( { item, value, path, name, netNameOf( *pin, path ), value ? POWER : FIXED,
                                        pin->IsGlobalPower() } );
                    places.back().m_isHiddenPin = !value;
                }

                break;
            }

            default: break;
            }
        }
    }

    // the sheet pins, each with the port below it
    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        std::vector<SCH_SHEET*> sheets;

        for( SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SHEET_T ) )
            sheets.push_back( static_cast<SCH_SHEET*>( item ) );

        std::sort( sheets.begin(), sheets.end(),
                   []( const SCH_SHEET* aFirst, const SCH_SHEET* aSecond )
                   {
                       return aFirst->m_Uuid < aSecond->m_Uuid;
                   } );

        for( SCH_SHEET* sheet : sheets )
        {
            SCH_SHEET_PATH below = path;
            below.push_back( sheet );

            for( SCH_SHEET_PIN* pin : sheet->GetPins() )
            {
                NAMED place{ pin, pin, path, pin->GetText(), netNameOf( *pin, path ), PORT, false };

                if( auto port = portsBelow.find( { below.PathAsString(), pin->GetText() } ); port != portsBelow.end() )
                    place.m_child = static_cast<int>( port->second );

                places.push_back( place );
            }
        }
    }

    return places;
}


void recalculate( SCHEMATIC& aSchematic )
{
    aSchematic.ConnectionGraph()->Recalculate( aSchematic.Hierarchy(), true );
}


/// The name of the net of every pin of the design, which are the nets a board has
std::map<std::pair<wxString, const SCH_PIN*>, wxString> netsOfPins( const SCH_SHEET_LIST& aHierarchy )
{
    std::map<std::pair<wxString, const SCH_PIN*>, wxString> nets;

    for( const SCH_SHEET_PATH& path : aHierarchy )
    {
        for( const SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            for( const SCH_PIN* pin : static_cast<const SCH_SYMBOL*>( item )->GetPins( &path ) )
                nets[{ path.PathAsString(), pin }] = netNameOf( *pin, path );
        }
    }

    return nets;
}


/// The names of the members of a bus which is named \a aName, through its aliases, prefix and ranges
void addMembers( const SCHEMATIC& aSchematic, const wxString& aName, const wxString& aPrefix,
                 std::set<wxString>& aMembers, std::set<wxString>& aSeen )
{
    wxString              name;
    std::vector<wxString> listed;

    const auto full = [&]( const wxString& aWord )
    {
        return aPrefix.IsEmpty() ? aWord : aPrefix + wxS( "." ) + aWord;
    };

    if( NET_SETTINGS::ParseBusVector( aName, &name, &listed ) )
    {
        for( const wxString& member : listed )
            aMembers.insert( full( member ) );
    }
    else if( NET_SETTINGS::ParseBusGroup( aName, &name, &listed ) )
    {
        const wxString prefix = name.IsEmpty() ? aPrefix : full( name );

        for( const wxString& word : listed )
        {
            const std::shared_ptr<BUS_ALIAS> alias = aSchematic.GetBusAlias( word );

            if( alias && aSeen.insert( word ).second )
            {
                for( const wxString& member : alias->Members() )
                {
                    aMembers.insert( prefix.IsEmpty() ? member : prefix + wxS( "." ) + member );
                    addMembers( aSchematic, member, prefix, aMembers, aSeen );
                }

                aSeen.erase( word );
            }
            else
            {
                aMembers.insert( prefix.IsEmpty() ? word : prefix + wxS( "." ) + word );
                addMembers( aSchematic, word, prefix, aMembers, aSeen );
            }
        }
    }
}


/**
 * The nets, by KiCad's names of them, which are members of a bus on any sheet: a bus names its members in its own
 * text, in that of a bus alias and on sheet pins, and no rename can follow all of those.
 */
std::set<wxString> busNets( const SCHEMATIC& aSchematic, const std::vector<NAMED>& aPlaces )
{
    std::set<wxString> members; // by the member's name
    std::set<wxString> nets;
    std::set<wxString> seen;

    for( const NAMED& place : aPlaces )
    {
        addMembers( aSchematic, place.m_name, wxEmptyString, members, seen );

        if( const SCH_CONNECTION* connection = place.m_item->Connection( &place.m_sheet );
            connection && connection->IsBus() )
        {
            for( const std::shared_ptr<SCH_CONNECTION>& member : connection->AllMembers() )
                nets.insert( member->Name() );
        }
    }

    for( const NAMED& place : aPlaces )
    {
        if( !place.m_net.IsEmpty() && members.count( place.m_name ) )
            nets.insert( place.m_net );
    }

    return nets;
}
} // namespace


ALTIUM_CASE_NAMES::ALTIUM_CASE_NAMES( SCHEMATIC& aSchematic ) :
        m_changes( aSchematic )
{
    // the nets are told by their names, which a design has only once its connectivity is worked out
    recalculate( aSchematic );

    const std::vector<NAMED> places = namedPlaces( aSchematic.Hierarchy() );
    const auto               pinsBefore = netsOfPins( aSchematic.Hierarchy() );
    const std::set<wxString> inBus = busNets( aSchematic, places );

    std::set<wxString> taken;

    for( const NAMED& place : places )
        taken.insert( place.m_name.Upper() );

    // Those nets which one item names, as in a sheet used twice, go together
    std::map<wxString, size_t> nets;

    for( const NAMED& place : places )
        nets.try_emplace( place.m_net, nets.size() );

    JOINED                      same( nets.size() );
    std::map<SCH_ITEM*, size_t> netOfItem;

    for( const NAMED& place : places )
    {
        if( !place.m_net.IsEmpty() && place.m_text )
            same.Join( nets.at( place.m_net ),
                       netOfItem.try_emplace( place.m_item, nets.at( place.m_net ) ).first->second );
    }

    std::map<size_t, wxString> nameOfNets; // the first in order of those that go together
    std::set<size_t>           fixed;      // of those, the ones which cannot be renamed

    for( const auto& [net, index] : nets )
    {
        nameOfNets.try_emplace( same.Of( index ), net );

        if( inBus.count( net ) )
            fixed.insert( same.Of( index ) );
    }

    for( const NAMED& place : places )
    {
        if( !place.m_net.IsEmpty() && place.m_isHiddenPin )
            fixed.insert( same.Of( nets.at( place.m_net ) ) );
    }

    std::vector<CLAIM> claims;

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        if( places[ii].m_net.IsEmpty() )
            continue;

        const size_t set = same.Of( nets.at( places[ii].m_net ) );

        claims.push_back(
                { ii, places[ii].m_name, nameOfNets.at( set ), fixed.count( set ) ? FIXED : places[ii].m_rank } );
    }

    MEETINGS                    meetings;
    const std::vector<wxString> given = suffixes( claims, places, taken, meetings );

    std::vector<wxString> names;

    for( const NAMED& place : places )
        names.push_back( place.m_name );

    for( size_t ii = 0; ii < claims.size(); ii++ )
    {
        if( !given[ii].IsEmpty() )
            names[claims[ii].m_place] = places[claims[ii].m_place].m_name + given[ii];
    }

    const auto sayJoined = [&]( const std::vector<std::pair<wxString, wxString>>& aPairs, const wxString& aWhy )
    {
        std::set<std::pair<wxString, wxString>> said;

        for( const auto& pair : aPairs )
        {
            if( said.insert( pair ).second )
            {
                m_report.push_back( wxString::Format( wxS( "nets %s and %s are one net in Altium, which ignores case "
                                                           "in net names (%s)" ),
                                                      UnescapeString( pair.first ), UnescapeString( pair.second ),
                                                      aWhy ) );
            }
        }
    };

    // Change the design, keeping what it was before each change
    std::set<EDA_TEXT*> done;

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        if( names[ii] == places[ii].m_name || !places[ii].m_text || !done.insert( places[ii].m_text ).second )
            continue;

        m_changes.m_texts.emplace_back( places[ii].m_text, places[ii].m_text->GetText() );
        places[ii].m_text->SetText( names[ii] );
    }

    if( !m_changes.m_texts.empty() )
        recalculate( aSchematic );

    // The rule above all others: the design's pins are divided into nets as they were.  Where they are not, nothing is
    // renamed
    std::vector<std::pair<wxString, wxString>> divisions;
    const auto                                 pinsNow = netsOfPins( aSchematic.Hierarchy() );

    for( const auto& [pin, net] : pinsBefore )
    {
        const auto now = pinsNow.find( pin );
        divisions.emplace_back( net, now == pinsNow.end() ? wxString() : now->second );
    }

    if( IsDividedOtherwise( divisions ) )
    {
        m_changes.Restore();
        sayJoined( meetings.m_all, wxS( "nothing is renamed, as that would change which pins are on which net" ) );
        return;
    }

    sayJoined( meetings.m_stuck, wxS( "a net which is a member of a bus, or which a part's hidden power pin names, "
                                      "is never renamed" ) );

    if( m_changes.m_texts.empty() )
        return;

    // What each net is called now: a net can have another name without a text of its own having changed, through a
    // sheet above
    const auto note = [&]( const wxString& aWas, const wxString& aNow )
    {
        if( aWas.IsEmpty() || aNow.IsEmpty() || aWas == aNow || !m_netNames.try_emplace( aWas, aNow ).second )
            return;

        m_report.push_back( wxString::Format( wxS( "net %s (written as %s: Altium ignores case in net names, and "
                                                   "would join it with another net)" ),
                                              UnescapeString( aWas ), UnescapeString( aNow ) ) );
    };

    for( const auto& [pin, net] : pinsBefore )
    {
        if( const auto now = pinsNow.find( pin ); now != pinsNow.end() )
            note( net, now->second );
    }

    // and the nets which have no pin
    const std::vector<NAMED> after = namedPlaces( aSchematic.Hierarchy() );

    for( size_t ii = 0; ii < std::min( places.size(), after.size() ); ii++ )
    {
        if( places[ii].m_item == after[ii].m_item
            && places[ii].m_sheet.PathAsString() == after[ii].m_sheet.PathAsString() )
            note( places[ii].m_net, after[ii].m_net );
    }
}


bool ALTIUM_CASE_NAMES::IsDividedOtherwise( const std::vector<std::pair<wxString, wxString>>& aPins )
{
    std::map<wxString, wxString> now;    // of each net before, the net its pins are on
    std::map<wxString, wxString> before; // and the other way round
    size_t                       alone = 0;

    for( const auto& [was, is] : aPins )
    {
        if( was.IsEmpty() )
            continue;

        // a pin which has lost its net is on none with another
        const wxString net = is.IsEmpty() ? wxString::Format( wxS( "\n%zu" ), ++alone ) : is;

        if( now.try_emplace( was, net ).first->second != net || before.try_emplace( net, was ).first->second != was )
            return true;
    }

    return false;
}


ALTIUM_CASE_NAMES::CHANGES::~CHANGES()
{
    Restore();
}


void ALTIUM_CASE_NAMES::CHANGES::Restore()
{
    if( m_texts.empty() )
        return;

    // Nothing may leave a destructor, and what cannot be put back must not keep the rest from it
    const auto quietly = []( const auto& aRestore )
    {
        try
        {
            aRestore();
        }
        catch( const std::exception& e )
        {
            wxLogError( wxS( "Altium export: the design could not be restored: %s" ), e.what() );
        }
        catch( ... )
        {
            wxLogError( wxS( "Altium export: the design could not be restored" ) );
        }
    };

    for( auto& [text, was] : m_texts )
    {
        quietly(
                [&]()
                {
                    // as it was to the byte: a field's own setter trims
                    text->EDA_TEXT::SetText( was );
                } );
    }

    quietly(
            [&]()
            {
                recalculate( m_schematic );
            } );

    m_texts.clear();
}
