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
#include <functional>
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
    FIXED, ///< not renamed: a member of a vector bus, which goes with its bus, or a part's hidden power pin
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


/// A name as one of the comparisons has it: a net's own, or the word before the range of a vector bus
struct CLAIM
{
    size_t   m_place; ///< in the list of NAMED
    wxString m_stem;  ///< what a suffix goes after
    wxString m_net;   ///< what is a net of its own
    RANK     m_rank;
};


/**
 * The suffix each claim is to have, empty for those which keep their names.  Claims meet where their stems are alike
 * but for case, on one sheet, or anywhere where both are global, or through a sheet pin and the label below it.
 */
std::vector<wxString> suffixes( const std::vector<CLAIM>& aClaims, const std::vector<NAMED>& aPlaces,
                                std::set<wxString>& aTaken, const wxString& aAfter )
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
            std::vector<wxString> stems;

            for( size_t kk = 0; kk < aClaims.size(); kk++ )
            {
                if( joined.Of( kk ) == set && aClaims[kk].m_net == nets[jj].second )
                    stems.push_back( aClaims[kk].m_stem );
            }

            wxString suffix;

            do
            {
                suffix = wxString::Format( wxS( "_%d" ), number++ ) + aAfter;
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


/// The words between the braces of a group bus with each one which \a aRename has another for replaced
wxString renameWords( const wxString& aWords, const std::function<wxString( const wxString& )>& aRename )
{
    wxString result;
    wxString word;

    for( wxUniChar character : aWords + wxS( " " ) )
    {
        if( character != ' ' )
        {
            word << character;
            continue;
        }

        if( !word.IsEmpty() )
            result << ( result.IsEmpty() ? wxS( "" ) : wxS( " " ) ) << aRename( word );

        word.clear();
    }

    return result;
}
} // namespace


ALTIUM_CASE_NAMES::ALTIUM_CASE_NAMES( SCHEMATIC& aSchematic ) :
        m_changes( aSchematic )
{
    // the nets are told by their names, which a design has only once its connectivity is worked out
    recalculate( aSchematic );

    const std::vector<NAMED> found = namedPlaces( aSchematic.Hierarchy() );
    std::vector<NAMED>       places = found;
    const auto               pinsBefore = netsOfPins( aSchematic.Hierarchy() );

    std::set<wxString> taken;

    for( const NAMED& place : places )
        taken.insert( place.m_name.Upper() );

    // the names as they are to be
    std::vector<wxString> names;

    for( const NAMED& place : places )
        names.push_back( place.m_name );

    // Vector buses first: a bus and the net labels of its members are renamed together
    std::vector<CLAIM>                                                   claims;
    std::map<std::pair<wxString, wxString>, std::pair<wxString, size_t>> members; // by sheet and name

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        wxString              stem;
        std::vector<wxString> listed;

        if( !NET_SETTINGS::ParseBusVector( places[ii].m_name, &stem, &listed ) )
            continue;

        claims.push_back( { ii, stem, stem, places[ii].m_rank } );
        taken.insert( stem.Upper() );

        for( const wxString& member : listed )
            members.try_emplace( { places[ii].m_sheet.PathAsString(), member }, stem, ii );
    }

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        const auto member = members.find( { places[ii].m_sheet.PathAsString(), places[ii].m_name } );

        if( member == members.end() )
            continue;

        places[ii].m_rank = FIXED;
        claims.push_back( { ii, member->second.first, member->second.first, places[member->second.second].m_rank } );
    }

    std::vector<wxString> given = suffixes( claims, places, taken, wxS( "_" ) );

    for( size_t ii = 0; ii < claims.size(); ii++ )
    {
        const size_t place = claims[ii].m_place;

        if( !given[ii].IsEmpty() )
            names[place] = claims[ii].m_stem + given[ii] + places[place].m_name.Mid( claims[ii].m_stem.length() );
    }

    // Then the nets.  Those which one item names, as in a sheet used twice, go together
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

    for( const auto& [net, index] : nets )
        nameOfNets.try_emplace( same.Of( index ), net );

    claims.clear();

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        if( !places[ii].m_net.IsEmpty() )
        {
            claims.push_back(
                    { ii, names[ii], nameOfNets.at( same.Of( nets.at( places[ii].m_net ) ) ), places[ii].m_rank } );
        }
    }

    given = suffixes( claims, places, taken, wxEmptyString );

    // A net which a hidden pin of a part names keeps that name: where another net has it in another case, Altium joins
    // the two, which the report has to say
    std::set<wxString> stuck;

    for( size_t ii = 0; ii < claims.size(); ii++ )
    {
        if( !given[ii].IsEmpty() && places[claims[ii].m_place].m_isHiddenPin )
            stuck.insert( claims[ii].m_net );
    }

    for( const wxString& net : stuck )
    {
        m_report.push_back( wxString::Format( wxS( "net %s (a part's hidden power pin names it, which cannot be "
                                                   "renamed: Altium ignores case in net names, and joins it with "
                                                   "another net)" ),
                                              UnescapeString( net ) ) );
    }

    // the members of group buses which have another name, by sheet
    std::map<std::pair<wxString, wxString>, wxString> renamed;

    for( size_t ii = 0; ii < claims.size(); ii++ )
    {
        const size_t place = claims[ii].m_place;

        if( given[ii].IsEmpty() || !places[place].m_text || stuck.count( claims[ii].m_net ) )
            continue;

        renamed[{ places[place].m_sheet.PathAsString(), names[place] }] = given[ii];
        names[place] += given[ii];
    }

    // Members of one group bus, which are the entries of its harness, whose names differ in case alone where no net
    // has told them apart, as where one of them is not used
    std::map<wxString, wxString> memberSuffixes; // by the member's name in full

    const auto hasPlace = [&]( const wxString& aName )
    {
        return std::ranges::any_of( places,
                                    [&]( const NAMED& aPlace )
                                    {
                                        return aPlace.m_name == aName;
                                    } );
    };

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        wxString              prefix;
        std::vector<wxString> listed;

        if( !NET_SETTINGS::ParseBusGroup( places[ii].m_name, &prefix, &listed ) )
            continue;

        std::vector<wxString> full;

        for( const wxString& word : listed )
        {
            const std::shared_ptr<BUS_ALIAS> alias = aSchematic.GetBusAlias( word );

            for( const wxString& member : alias ? alias->Members() : std::vector<wxString>{ word } )
                full.push_back( prefix.IsEmpty() ? member : prefix + wxS( "." ) + member );
        }

        // a member which is used keeps its name before one which is not
        std::stable_partition( full.begin(), full.end(), hasPlace );

        std::map<wxString, wxString> entries; // the member which has each name, ignoring case

        for( const wxString& member : full )
        {
            const auto     net = renamed.find( { places[ii].m_sheet.PathAsString(), member } );
            const auto     entry = memberSuffixes.find( member );
            const wxString suffix = entry != memberSuffixes.end() ? entry->second
                                    : net != renamed.end()        ? net->second
                                                                  : wxString();

            if( entries.try_emplace( ( member + suffix ).Upper(), member ).first->second == member )
                continue;

            wxString other;
            int      number = 2;

            do
            {
                other = suffix + wxString::Format( wxS( "_%d" ), number++ );
            } while( taken.count( ( member + other ).Upper() ) );

            taken.insert( ( member + other ).Upper() );
            entries.emplace( ( member + other ).Upper(), member );
            memberSuffixes[member] = other;
            m_report.push_back( wxString::Format( wxS( "bus member %s (written as %s: its name differs from that of "
                                                       "another member of its bus only in case)" ),
                                                  UnescapeString( member ), UnescapeString( member + other ) ) );
        }
    }

    // and the net labels of those, on whatever sheet
    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        if( auto extra = memberSuffixes.find( places[ii].m_name ); extra != memberSuffixes.end() )
            names[ii] = places[ii].m_name + extra->second;
    }

    // A group bus names its members in its own text, or in that of a bus alias
    std::map<wxString, std::map<wxString, wxString>> aliasWords; // what each alias's words are to have after them

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        wxString              prefix;
        std::vector<wxString> listed;

        if( !NET_SETTINGS::ParseBusGroup( places[ii].m_name, &prefix, &listed ) )
            continue;

        const auto suffixOf = [&]( const wxString& aWord )
        {
            const wxString full = prefix.IsEmpty() ? aWord : prefix + wxS( "." ) + aWord;
            const auto     found = renamed.find( { places[ii].m_sheet.PathAsString(), full } );

            if( const auto entry = memberSuffixes.find( full ); entry != memberSuffixes.end() )
                return entry->second;

            return found == renamed.end() ? wxString() : found->second;
        };

        for( const wxString& word : listed )
        {
            if( const std::shared_ptr<BUS_ALIAS> alias = aSchematic.GetBusAlias( word ) )
            {
                for( const wxString& member : alias->Members() )
                {
                    if( const wxString suffix = suffixOf( member ); !suffix.IsEmpty() )
                        aliasWords[alias->GetName()][member] = suffix;
                }
            }
        }

        const wxString text = names[ii];
        const int      open = text.Find( '{' );

        if( open == wxNOT_FOUND || !text.EndsWith( wxS( "}" ) ) )
            continue;

        names[ii] = text.Left( open + 1 )
                    + renameWords( text.Mid( open + 1, text.length() - open - 2 ),
                                   [&]( const wxString& aWord )
                                   {
                                       return aWord + suffixOf( aWord );
                                   } )
                    + wxS( "}" );
    }

    // Change the design, keeping what it was before each change
    std::set<EDA_TEXT*> done;
    std::vector<size_t> renamedPlaces;

    for( size_t ii = 0; ii < places.size(); ii++ )
    {
        if( names[ii] == places[ii].m_name || !places[ii].m_text )
            continue;

        renamedPlaces.push_back( ii );

        if( !done.insert( places[ii].m_text ).second )
            continue;

        m_changes.m_texts.emplace_back( places[ii].m_text, places[ii].m_text->GetText() );
        places[ii].m_text->SetText( names[ii] );
    }

    // The aliases are changed as they are, which leaves the project's table of them alone
    for( const std::shared_ptr<BUS_ALIAS>& alias : aSchematic.GetAllBusAliases() )
    {
        const auto words = aliasWords.find( alias->GetName() );

        if( words == aliasWords.end() )
            continue;

        std::vector<wxString> replaced = alias->Members();

        for( wxString& member : replaced )
        {
            if( const auto suffix = words->second.find( member ); suffix != words->second.end() )
                member += suffix->second;
        }

        m_changes.m_aliases.emplace_back( alias, alias->Members() );
        alias->SetMembers( replaced );
    }

    if( m_changes.m_texts.empty() && m_changes.m_aliases.empty() )
        return;

    recalculate( aSchematic );

    // What each net is called now: a net can have another name without a text of its own having changed, through a bus
    // or a sheet above
    const auto note = [&]( const wxString& aWas, const wxString& aNow )
    {
        if( aWas.IsEmpty() || aNow.IsEmpty() || aWas == aNow || !m_netNames.try_emplace( aWas, aNow ).second )
            return;

        m_report.push_back( wxString::Format( wxS( "net %s (written as %s: Altium ignores case in net names, and "
                                                   "would join it with another net)" ),
                                              UnescapeString( aWas ), UnescapeString( aNow ) ) );
    };

    const auto pinsNow = netsOfPins( aSchematic.Hierarchy() );

    for( const auto& [pin, net] : pinsBefore )
    {
        if( const auto now = pinsNow.find( pin ); now != pinsNow.end() )
            note( net, now->second );
    }

    std::vector<std::pair<wxString, wxString>> divisions;

    for( const auto& [pin, net] : pinsBefore )
    {
        const auto now = pinsNow.find( pin );
        divisions.emplace_back( net, now == pinsNow.end() ? wxString() : now->second );
    }

    const std::vector<wxString> divided = DividedOtherwise( divisions );
    m_report.insert( m_report.end(), divided.begin(), divided.end() );

    // and the nets which have no pin
    const std::vector<NAMED> after = namedPlaces( aSchematic.Hierarchy() );

    for( size_t ii = 0; ii < std::min( found.size(), after.size() ); ii++ )
    {
        if( found[ii].m_item == after[ii].m_item
            && found[ii].m_sheet.PathAsString() == after[ii].m_sheet.PathAsString() )
            note( found[ii].m_net, after[ii].m_net );
    }
}


std::vector<wxString> ALTIUM_CASE_NAMES::DividedOtherwise( const std::vector<std::pair<wxString, wxString>>& aPins )
{
    std::map<wxString, std::set<wxString>> now;    // of each net before, the nets its pins are on
    std::map<wxString, std::set<wxString>> before; // and the other way round
    size_t                                 alone = 0;

    for( const auto& [was, is] : aPins )
    {
        if( was.IsEmpty() )
            continue;

        // a pin which has lost its net is on none with another
        const wxString net = is.IsEmpty() ? wxString::Format( wxS( "\n%zu" ), ++alone ) : is;

        now[was].insert( net );
        before[net].insert( was );
    }

    std::vector<wxString> lines;

    for( const auto& [was, nets] : now )
    {
        const bool isJoined = std::ranges::any_of( nets,
                                                   [&]( const wxString& aNet )
                                                   {
                                                       return before.at( aNet ).size() > 1;
                                                   } );

        if( nets.size() > 1 || isJoined )
        {
            lines.push_back( wxString::Format( wxS( "net %s (renaming for Altium, which ignores case in net names, has "
                                                    "%s it: check this net there)" ),
                                               UnescapeString( was ),
                                               nets.size() > 1 ? wxS( "divided" ) : wxS( "joined another to" ) ) );
        }
    }

    return lines;
}


ALTIUM_CASE_NAMES::CHANGES::~CHANGES()
{
    if( m_texts.empty() && m_aliases.empty() )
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

    for( auto& [alias, members] : m_aliases )
    {
        quietly(
                [&]()
                {
                    alias->SetMembers( members );
                } );
    }

    quietly(
            [&]()
            {
                recalculate( m_schematic );
            } );
}
