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

#include "import_net_reconciler.h"

#include <board.h>
#include <footprint.h>
#include <import_net_names.h>
#include <netinfo.h>
#include <netlist_reader/pcb_netlist.h>
#include <pad.h>
#include <pcb_field.h>
#include <board_design_settings.h>
#include <reporter.h>
#include <template_fieldnames.h>

#include <deque>
#include <map>
#include <set>
#include <vector>


namespace
{
using PIN = std::pair<FOOTPRINT*, wxString>;
using PIN_SET = std::set<PIN>;


// a reference used twice, or not yet assigned, names no single footprint
std::map<wxString, FOOTPRINT*> uniqueFootprints( BOARD& aBoard )
{
    std::map<wxString, FOOTPRINT*> footprints;
    std::set<wxString>             repeated;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( footprint->GetReference().EndsWith( wxS( "?" ) ) )
            continue;

        if( !footprints.emplace( footprint->GetReference(), footprint ).second )
            repeated.insert( footprint->GetReference() );
    }

    for( const wxString& ref : repeated )
        footprints.erase( ref );

    return footprints;
}


// the footprint of each schematic part whose path one footprint carries: a path tells the channels of a repeated
// sheet apart, whatever their references
std::map<const COMPONENT*, FOOTPRINT*> footprintsByPath( BOARD& aBoard, NETLIST& aNetlist )
{
    std::map<KIID_PATH, FOOTPRINT*> paths;
    std::set<KIID_PATH>             repeated;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( !footprint->GetPath().empty() && !paths.emplace( footprint->GetPath(), footprint ).second )
            repeated.insert( footprint->GetPath() );
    }

    for( const KIID_PATH& path : repeated )
        paths.erase( path );

    std::map<const COMPONENT*, FOOTPRINT*> matches;

    for( unsigned i = 0; i < aNetlist.GetCount(); i++ )
    {
        const COMPONENT* component = aNetlist.GetComponent( i );

        // a part of several units is placed under any one of their ids
        for( const KIID& unit : component->GetKIIDs() )
        {
            KIID_PATH path = component->GetPath();
            path.push_back( unit );

            if( auto found = paths.find( path ); found != paths.end() )
            {
                matches.emplace( component, found->second );
                break;
            }
        }
    }

    return matches;
}


// the footprint of each schematic part: by its path, else by a reference which names one part and one footprint
std::map<const COMPONENT*, FOOTPRINT*> matchFootprints( BOARD& aBoard, NETLIST& aNetlist )
{
    std::map<const COMPONENT*, FOOTPRINT*> matches = footprintsByPath( aBoard, aNetlist );
    std::map<wxString, FOOTPRINT*>         byReference = uniqueFootprints( aBoard );
    std::map<wxString, int>                parts;
    std::set<FOOTPRINT*>                   taken;

    for( const auto& [component, footprint] : matches )
        taken.insert( footprint );

    for( unsigned i = 0; i < aNetlist.GetCount(); i++ )
        parts[aNetlist.GetComponent( i )->GetReference()]++;

    for( unsigned i = 0; i < aNetlist.GetCount(); i++ )
    {
        const COMPONENT* component = aNetlist.GetComponent( i );
        auto             found = byReference.find( component->GetReference() );

        if( found != byReference.end() && parts.at( component->GetReference() ) == 1 && !taken.count( found->second ) )
        {
            matches.emplace( component, found->second );
        }
    }

    return matches;
}
} // namespace


int ReconcileImportedReferences( BOARD& aBoard, NETLIST& aNetlist )
{
    std::set<wxString> boardRefs;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
        boardRefs.insert( footprint->GetReference() );

    std::set<wxString> schematicRefs;

    // the schematic references no footprint carries, by upper case, with a count to spot ambiguity
    std::map<wxString, std::pair<wxString, int>> orphans;

    for( unsigned i = 0; i < aNetlist.GetCount(); i++ )
    {
        const wxString ref = aNetlist.GetComponent( i )->GetReference();

        schematicRefs.insert( ref );

        if( boardRefs.count( ref ) )
            continue;

        auto& orphan = orphans[ref.Upper()];
        orphan.first = ref;
        orphan.second++;
    }

    // Allegro upper cases a reference and the importer prefixes one that starts with a digit
    std::map<wxString, std::vector<FOOTPRINT*>> claims;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        const wxString ref = footprint->GetReference();

        if( ref.EndsWith( wxS( "?" ) ) || schematicRefs.count( ref ) )
            continue;

        wxString key = ref.Upper();

        // the importer prefixes only a reference that starts with a non-letter
        const bool prefixed = key.StartsWith( wxS( "UNK" ) ) && key.length() > 3 && !wxIsalpha( key[3] );

        if( prefixed && orphans.count( key ) && orphans.count( key.Mid( 3 ) ) )
            continue;

        if( prefixed && !orphans.count( key ) )
            key = key.Mid( 3 );

        if( orphans.count( key ) )
            claims[key].push_back( footprint );
    }

    int renamed = 0;

    for( const auto& [key, footprints] : claims )
    {
        const auto& orphan = orphans.at( key );

        if( orphan.second != 1 || footprints.size() != 1 )
            continue;

        footprints.front()->SetReference( orphan.first );
        renamed++;
    }

    return renamed;
}


NET_RECONCILE_RESULT ReconcileImportedNetNames( BOARD& aBoard, NETLIST& aNetlist, REPORTER& aReporter )
{
    NET_RECONCILE_RESULT result;

    std::map<const COMPONENT*, FOOTPRINT*> footprints = matchFootprints( aBoard, aNetlist );
    std::set<FOOTPRINT*>                   shared;
    PIN_SET                                boardPins;

    for( const auto& [component, footprint] : footprints )
    {
        shared.insert( footprint );

        for( PAD* pad : footprint->Pads() )
            boardPins.emplace( footprint, pad->GetNumber() );
    }

    // the pins of every schematic net which have a pad, and every such pin: a pin or a pad which only one of the two
    // documents has says nothing about how they divide the nets
    std::map<wxString, PIN_SET> schematicNets;
    PIN_SET                     schematicPins;

    for( unsigned i = 0; i < aNetlist.GetCount(); i++ )
    {
        const COMPONENT* component = aNetlist.GetComponent( i );
        auto             found = footprints.find( component );

        if( found == footprints.end() )
            continue;

        for( unsigned j = 0; j < component->GetNetCount(); j++ )
        {
            const COMPONENT_NET& pin = component->GetNet( j );
            const PIN            key( found->second, pin.GetPinName() );

            if( !boardPins.count( key ) )
                continue;

            // a pin on no named net still counts: a board net which joins its pad to others differs
            schematicPins.insert( key );

            if( !pin.GetNetName().IsEmpty() )
                schematicNets[pin.GetNetName()].insert( key );
        }
    }

    std::map<PIN_SET, wxString> schematicNameByPins;

    for( const auto& [name, pins] : schematicNets )
        schematicNameByPins.emplace( pins, name );

    // the pads of every board net, and the pads without one
    std::map<wxString, PIN_SET>      boardNets;
    std::map<PIN, std::vector<PAD*>> bareJoins;

    for( FOOTPRINT* footprint : shared )
    {
        for( PAD* pad : footprint->Pads() )
        {
            PIN key( footprint, pad->GetNumber() );

            if( !schematicPins.count( key ) )
                continue;

            if( pad->GetNetCode() > 0 )
                boardNets[pad->GetNetname()].insert( key );
            else
                bareJoins[key].push_back( pad );
        }
    }

    std::map<wxString, wxString> renames;

    for( const auto& [boardName, pins] : boardNets )
    {
        auto match = schematicNameByPins.find( pins );

        if( match == schematicNameByPins.end() )
        {
            result.m_differing.push_back( boardName );
            aReporter.Report(
                    wxString::Format( _( "Board net '%s' does not match a single schematic net.\n" ), boardName ),
                    RPT_SEVERITY_INFO );
            continue;
        }

        if( match->second == boardName )
            result.m_alreadyNamed++;
        else
            renames.emplace( boardName, match->second );
    }

    // a rename onto a name a board net keeps would reject the whole batch, and dropping one such rename can
    // leave the name that another rename was moving onto occupied
    for( bool removed = true; removed; )
    {
        removed = false;

        for( auto it = renames.begin(); it != renames.end(); )
        {
            if( aBoard.FindNet( it->second ) && !renames.count( it->second ) )
            {
                result.m_differing.push_back( it->first );
                aReporter.Report( wxString::Format( _( "Board net '%s' keeps its name: the schematic's name for it, "
                                                       "'%s', is another board net's.\n" ),
                                                    it->first, it->second ),
                                  RPT_SEVERITY_INFO );
                it = renames.erase( it );
                removed = true;
            }
            else
            {
                ++it;
            }
        }
    }

    if( ApplyImportedNetNameMap( aBoard, renames, aReporter ) )
    {
        result.m_renamed = static_cast<int>( renames.size() );
        result.m_renames = renames;
    }

    // the schematic names a net that joins one pin, which the board leaves without a net
    for( const auto& [name, pins] : schematicNets )
    {
        if( pins.size() != 1 || !name.StartsWith( wxS( "unconnected-(" ) ) || aBoard.FindNet( name ) )
            continue;

        auto bare = bareJoins.find( *pins.begin() );

        if( bare == bareJoins.end() )
            continue;

        NETINFO_ITEM* net = new NETINFO_ITEM( &aBoard, name );
        aBoard.Add( net );

        for( PAD* pad : bare->second )
            pad->SetNet( net );

        result.m_unconnectedAssigned++;
    }

    result.m_conflicting = static_cast<int>( result.m_differing.size() );

    aReporter.Report( wxString::Format( _( "Named %d board nets after the schematic, %d already matched, %d differ "
                                           "and %d unconnected pads named.\n" ),
                                        result.m_renamed, result.m_alreadyNamed, result.m_conflicting,
                                        result.m_unconnectedAssigned ),
                      RPT_SEVERITY_INFO );

    return result;
}


int FillImportedFootprintFields( BOARD& aBoard, NETLIST& aNetlist )
{
    std::map<const COMPONENT*, FOOTPRINT*> footprints = matchFootprints( aBoard, aNetlist );
    int                                    filled = 0;

    // Update PCB from Schematic treats these as handled separately or not editable on the board
    const std::set<wxString> skipped = { GetDefaultFieldName( FIELD_T::REFERENCE, UNTRANSLATED ),
                                         GetDefaultFieldName( FIELD_T::VALUE, UNTRANSLATED ),
                                         GetDefaultFieldName( FIELD_T::FOOTPRINT, UNTRANSLATED ),
                                         wxS( "Component Class" ) };

    for( unsigned i = 0; i < aNetlist.GetCount(); i++ )
    {
        COMPONENT* component = aNetlist.GetComponent( i );
        auto       found = footprints.find( component );

        if( found == footprints.end() )
            continue;

        FOOTPRINT* footprint = found->second;
        bool       changed = false;

        if( footprint->GetValue().IsEmpty() && !component->GetValue().IsEmpty() )
        {
            footprint->SetValue( component->GetValue() );
            changed = true;
        }

        for( const auto& [name, value] : component->GetFields() )
        {
            if( skipped.count( name ) )
                continue;

            // an empty field still has to exist, as the schematic parity check looks for it
            if( PCB_FIELD* existing = footprint->HasField( name ) ? footprint->GetField( name ) : nullptr )
            {
                if( existing->GetText().IsEmpty() && !value.IsEmpty() )
                {
                    existing->SetText( value );
                    changed = true;
                }

                continue;
            }

            PCB_FIELD* field = new PCB_FIELD( footprint, FIELD_T::USER );
            footprint->Add( field );

            field->SetName( name );
            field->SetText( value );
            field->SetVisible( false );
            field->SetLayer( footprint->GetLayer() == F_Cu ? F_Fab : B_Fab );
            field->SetPosition( footprint->GetPosition() );
            field->Rotate( footprint->GetPosition(), footprint->GetOrientation() );
            field->StyleFromSettings( aBoard.GetDesignSettings(), true );
            changed = true;
        }

        if( changed )
            filled++;
    }

    return filled;
}


IMPORT_RECONCILE_RESULT ReconcileImportedBoard( BOARD& aBoard, NETLIST& aNetlist, REPORTER& aReporter )
{
    IMPORT_RECONCILE_RESULT result;

    result.m_referencesRenamed = ReconcileImportedReferences( aBoard, aNetlist );

    // the importers give symbols and footprints unrelated ids, so the board is linked to the
    // schematic by reference, as Update PCB from Schematic would link it
    // A footprint which already has a part's path is that part's, whatever its reference says: channels may share
    // or trade references.  It takes that part's sheet here and is left out of the linking by reference, and so is
    // every footprint whose reference is that part's or is on the board twice
    const std::map<const COMPONENT*, FOOTPRINT*> byPath = footprintsByPath( aBoard, aNetlist );
    const std::map<wxString, FOOTPRINT*>         byReference = uniqueFootprints( aBoard );
    std::set<FOOTPRINT*>                         matched;
    std::set<wxString>                           matchedReferences;

    for( const auto& [component, footprint] : byPath )
    {
        NETLIST::SetFootprintSheet( *footprint, *component );
        matched.insert( footprint );
        matchedReferences.insert( component->GetReference() );
    }

    std::deque<FOOTPRINT*> rest;

    for( const auto& [reference, footprint] : byReference )
    {
        if( !matched.count( footprint ) && !matchedReferences.count( reference ) )
            rest.push_back( footprint );
    }

    result.m_footprintsLinked = static_cast<int>( matched.size() ) + aNetlist.LinkFootprintsByReference( rest );

    result.m_nets = ReconcileImportedNetNames( aBoard, aNetlist, aReporter );
    result.m_footprintsFilled = FillImportedFootprintFields( aBoard, aNetlist );

    return result;
}
