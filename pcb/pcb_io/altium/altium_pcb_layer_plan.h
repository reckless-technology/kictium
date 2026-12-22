/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a PCB library, the primitive record
 * layouts and the fixed tails of the pad and text records, re-implemented here from reading its
 * PcbLib writer.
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

#ifndef ALTIUM_PCB_LAYER_PLAN_H
#define ALTIUM_PCB_LAYER_PLAN_H

#include "altium_pcb_writing.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <board.h>
#include <layer_ids.h>

/// The parts of the Altium PCB writers (altium_pcblib_writer.cpp, altium_pcbdoc_writer.cpp) that more
/// than one of their files uses (#867); internal to them.
namespace ALTIUM_PCB_WRITING
{

constexpr PCB_LAYER_ID USER_LAYERS[MECHANICAL_SLOTS] = { User_1,  User_2,  User_3,  User_4,  User_5,  User_6,
                                                         User_7,  User_8,  User_9,  User_10, User_11, User_12,
                                                         User_13, User_14, User_15, User_16 };


/// The kind Altium gives a mechanical layer that stands for a KiCad technical layer; the reader's inverse
const char* mechanicalKind( PCB_LAYER_ID aLayer );


/// The name a layer of \a aKind (a mechanicalKind()) has in Altium, or null for a kind with none
const char* kindLayerName( const char* aKind );


/// The layers of the layer table, as Altium numbers them: the 72 of a board, then the ten it keeps beside them
constexpr int TABLE_LAYER_COUNT = 82;


/// What a board says about one layer of its stackup, in the strings the layer table holds them
struct STACK_LAYER
{
    std::string name;
    std::string copperThickness = "1.4mil";
    std::string dielectricHeight = "12.6mil";
    std::string dielectricConstant = "4.800";
    std::string dielectricMaterial = "FR-4";
};


/// A front layer and the back layer that flipping a footprint exchanges it with
using LAYER_PAIR = std::pair<PCB_LAYER_ID, PCB_LAYER_ID>;


/// The pairs among KiCad's technical layers that are written on mechanical layers
constexpr LAYER_PAIR TECHNICAL_PAIRS[] = { { F_Fab, B_Fab }, { F_CrtYd, B_CrtYd }, { F_Adhes, B_Adhes } };


/// The User layers of \a aBoard that it pairs, each front one with its back one
std::vector<LAYER_PAIR> userLayerPairs( const BOARD& aBoard );


/**
 * Which Altium layer each KiCad layer is written on. The copper and technical layers have fixed numbers;
 * User_n is the nth mechanical layer, which is where the reader looks for it; the courtyard, assembly and
 * other layers with a kind take the mechanical layers that are left, and the layer table says which kind each is.
 *
 * Altium moves a flipped component's drawing to the other side only between mechanical layers declared as a pair, so
 * where one side of a pair is used, the other gets a mechanical layer too, if one is left once every used layer has
 * its own (#989). A pair with neither side used gets none.
 */
class LAYER_PLAN
{
public:
    explicit LAYER_PLAN( const std::set<PCB_LAYER_ID>& aUsed, const std::vector<LAYER_PAIR>& aUserPairs = {} )
    {
        std::vector<LAYER_PAIR> pairs( std::begin( TECHNICAL_PAIRS ), std::end( TECHNICAL_PAIRS ) );
        std::set<PCB_LAYER_ID>  otherSides;
        std::set<PCB_LAYER_ID>  kinds; // the layers with a kind that get a slot
        std::set<int>           free;

        pairs.insert( pairs.end(), aUserPairs.begin(), aUserPairs.end() );

        for( const auto& [front, back] : pairs )
        {
            if( aUsed.count( front ) != aUsed.count( back ) )
                otherSides.insert( aUsed.count( front ) ? back : front );
        }

        auto give = [&]( PCB_LAYER_ID aLayer, int aSlot )
        {
            m_mechanical[aLayer] = aSlot;
            free.erase( aSlot );

            if( !aUsed.count( aLayer ) )
                m_reserved.insert( aSlot );
        };

        for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
            free.insert( slot );

        // Which layers get a slot: every used one first, then the other sides, so that none of those takes the place of
        // a layer something is on. A User layer's slot is its number
        for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
        {
            if( aUsed.count( USER_LAYERS[slot - 1] ) )
                give( USER_LAYERS[slot - 1], slot );
        }

        auto addKinds = [&]( const std::set<PCB_LAYER_ID>& aLayers )
        {
            for( PCB_LAYER_ID layer : aLayers )
            {
                if( mechanicalKind( layer ) && kinds.size() < free.size() )
                    kinds.insert( layer );
            }
        };

        addKinds( aUsed );

        for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
        {
            if( otherSides.count( USER_LAYERS[slot - 1] ) && kinds.size() < free.size() )
                give( USER_LAYERS[slot - 1], slot );
        }

        addKinds( otherSides );

        // Which slot each layer with a kind gets: the front of a pair before its back, as in Altium's own files
        for( const auto& [front, back] : TECHNICAL_PAIRS )
        {
            for( PCB_LAYER_ID layer : { front, back } )
            {
                if( kinds.erase( layer ) )
                    give( layer, *free.begin() );
            }
        }

        for( PCB_LAYER_ID layer : kinds )
            give( layer, *free.begin() );

        for( const auto& [front, back] : pairs )
        {
            if( m_mechanical.count( front ) && m_mechanical.count( back ) )
                m_pairs.emplace_back( m_mechanical[front], m_mechanical[back] );
            else if( m_mechanical.count( front ) || m_mechanical.count( back ) )
                m_undeclaredPairs++;
        }
    }

    /// The mechanical layers that are pairs, front and back, by their numbers from 1
    const std::vector<std::pair<int, int>>& Pairs() const { return m_pairs; }

    /// How many pairs have one side on a mechanical layer and no layer left for the other
    int UndeclaredPairs() const { return m_undeclaredPairs; }

    /// Whether mechanical layer \a aSlot is there only as the other side of a used one, with nothing on it
    bool IsReserved( int aSlot ) const { return m_reserved.count( aSlot ) > 0; }

    const std::map<PCB_LAYER_ID, int>& Mechanical() const { return m_mechanical; }

    /// The name Altium gives layer \a aNumber when its user has given none: a mechanical layer that stands for a
    /// KiCad technical layer is named by its kind (#969)
    std::string AltiumName( int aNumber ) const
    {
        for( const auto& [layer, slot] : m_mechanical )
        {
            if( ALTIUM_FIRST_MECHANICAL + slot - 1 == aNumber )
            {
                if( const char* name = kindLayerName( mechanicalKind( layer ) ) )
                    return name;
            }
        }

        return defaultLayerName( aNumber );
    }

    /// The Altium layer for \a aLayer, or 0 if the library has no place for it
    int Altium( PCB_LAYER_ID aLayer ) const
    {
        if( aLayer == F_Cu )
            return ALTIUM_TOP;

        if( aLayer == B_Cu )
            return ALTIUM_BOTTOM;

        if( IsInnerCopperLayer( aLayer ) )
            return 1 + static_cast<int>( CopperLayerToOrdinal( aLayer ) );

        switch( aLayer )
        {
        case F_SilkS: return 33;
        case B_SilkS: return 34;
        case F_Paste: return 35;
        case B_Paste: return 36;
        case F_Mask: return 37;
        case B_Mask: return 38;
        default: break;
        }

        auto found = m_mechanical.find( aLayer );
        return found == m_mechanical.end() ? 0 : ALTIUM_FIRST_MECHANICAL + found->second - 1;
    }

    /// The layer table, one entry for each of the 72 layers Altium numbers
    std::string LayerTable( int aCopperCount = 0, const std::map<int, STACK_LAYER>* aStack = nullptr ) const
    {
        // A board's copper layers are the top, the mid layers it has and the bottom, in that order
        std::map<int, int> next;
        std::map<int, int> previous;

        if( aCopperCount > 0 )
        {
            std::vector<int> chain;

            for( int layer = 1; layer <= aCopperCount - 1 && layer < 32; layer++ )
                chain.push_back( layer );

            chain.push_back( 32 );

            for( size_t i = 0; i < chain.size(); i++ )
            {
                next[chain[i]] = i + 1 < chain.size() ? chain[i + 1] : 0;
                previous[chain[i]] = i > 0 ? chain[i - 1] : 0;
            }
        }

        std::map<int, std::string> kinds;
        std::set<int>              enabled;

        // The first mechanical layer is enabled in every board, as in a new board of Altium's (#969); the 3D bodies
        // are on it
        enabled.insert( 1 );

        for( const auto& [layer, slot] : m_mechanical )
        {
            enabled.insert( slot );

            if( const char* kind = mechanicalKind( layer ) )
                kinds[slot] = kind;
        }

        std::string text;

        for( int number = 1; number <= TABLE_LAYER_COUNT; number++ )
        {
            std::string prefix = "|LAYER" + std::to_string( number );
            std::string name = AltiumName( number );

            STACK_LAYER stack;

            if( aStack && aStack->count( number ) )
            {
                stack = aStack->at( number );

                if( !stack.name.empty() )
                    name = stack.name;
            }

            int previousLayer = number == 1 ? 0 : number - 1;
            int nextLayer = number == 32 ? 0 : number + 1;

            if( aCopperCount > 0 && number <= 32 )
            {
                previousLayer = previous.count( number ) ? previous[number] : 0;
                nextLayer = next.count( number ) ? next[number] : 0;
            }

            text += prefix + "NAME=" + name;
            text += prefix + "PREV=" + std::to_string( previousLayer );
            text += prefix + "NEXT=" + std::to_string( nextLayer );

            if( number >= ALTIUM_FIRST_MECHANICAL && number < ALTIUM_FIRST_MECHANICAL + MECHANICAL_SLOTS )
            {
                int slot = number - ALTIUM_FIRST_MECHANICAL + 1;

                text += prefix + "MECHENABLED=" + ( enabled.count( slot ) ? "TRUE" : "FALSE" );

                if( kinds.count( slot ) )
                    text += prefix + "MECHKIND=" + kinds[slot];
            }
            else
            {
                text += prefix + "MECHENABLED=FALSE";
            }

            text += prefix + "COPTHICK=" + stack.copperThickness;
            text += prefix + "DIELTYPE=" + ( aStack ? "1" : "0" );
            text += prefix + "DIELCONST=" + stack.dielectricConstant;
            text += prefix + "DIELHEIGHT=" + stack.dielectricHeight;
            text += prefix + "DIELMATERIAL=" + stack.dielectricMaterial;
        }

        // The mechanical layers 17 to 32 a board keeps apart from the table above
        for( int index = 0; index < 16; index++ )
        {
            const std::string prefixV7 = "|LAYERV7_" + std::to_string( index );

            text += prefixV7 + "LAYERID=" + std::to_string( 0x01020000u + 17u + static_cast<unsigned>( index ) );
            text += prefixV7 + "NAME=Mechanical " + std::to_string( 17 + index );
            text += prefixV7 + "PREV=16973824" + prefixV7 + "NEXT=16973824" + prefixV7 + "MECHENABLED=FALSE";
            text += prefixV7 + "COPTHICK=1.4mil" + prefixV7 + "DIELTYPE=0" + prefixV7 + "DIELCONST=4.800";
            text += prefixV7 + "DIELHEIGHT=12.6mil" + prefixV7 + "DIELMATERIAL=FR-4";
        }

        return text;
    }

private:
    std::map<PCB_LAYER_ID, int>      m_mechanical;
    std::vector<std::pair<int, int>> m_pairs;
    std::set<int>                    m_reserved;
    int                              m_undeclaredPairs = 0;
};


/// What the stackup of a board says about the layers of the layer table, by Altium layer number
std::map<int, STACK_LAYER> stackLayers( BOARD& aBoard, const LAYER_PLAN& aPlan, int aCopperCount,
                                        const std::vector<int>& aCopperNumbers );


/**
 * The layer stack of a board as Altium Designer 21 keeps it in the record of the board: the master and board stacks
 * and the layers of the stack in the order the board is built, then the cache of every other layer the editor can
 * switch on (all of them with the identity Altium gives each), the same again in the older V8 naming, the layer
 * sets the tabs under the board come from, and the toggles. Without them Altium knows a board by its copper layers
 * only: it shows two tabs, and puts the other layers' primitives on no layer it can name.
 */
class LAYER_STACK_WRITER
{
public:
    LAYER_STACK_WRITER( const LAYER_PLAN& aPlan, int aCopperCount, const std::map<int, STACK_LAYER>& aStack,
                        const std::set<int>& aUsed, const std::string& aSeed, bool aHasBodies ) :
            m_plan( aPlan ),
            m_copperCount( aCopperCount ),
            m_stack( aStack ),
            m_used( aUsed ),
            m_hasBodies( aHasBodies )
    {
        m_masterId = guidText( aSeed + "/master" );
        m_stackId = guidText( aSeed + "/stack" );
        m_seed = aSeed;
        buildEntries();
    }

    /// The identity of the board's layer stack, which the board region names
    const std::string& StackId() const { return m_stackId; }

    /// V9 stack and cache, V8 stack, the stack's defaults and the table of the layers' own settings come after
    std::string Stack() const
    {
        std::string text;
        put( text, "V9_MASTERSTACK_STYLE", "0" );
        put( text, "V9_MASTERSTACK_ID", m_masterId );
        put( text, "V9_MASTERSTACK_NAME", "Master layer stack" );
        put( text, "V9_MASTERSTACK_SHOWTOPDIELECTRIC", "FALSE" );
        put( text, "V9_MASTERSTACK_SHOWBOTTOMDIELECTRIC", "FALSE" );
        put( text, "V9_MASTERSTACK_ISFLEX", "FALSE" );
        put( text, "V9_SUBSTACK0_ID", m_stackId );
        put( text, "V9_SUBSTACK0_NAME", "Board Layer Stack" );
        put( text, "V9_SUBSTACK0_SHOWTOPDIELECTRIC", "FALSE" );
        put( text, "V9_SUBSTACK0_SHOWBOTTOMDIELECTRIC", "FALSE" );
        put( text, "V9_SUBSTACK0_ISFLEX", "FALSE" );
        put( text, "V9_SUBSTACK0_SERVICE", "FALSE" );
        put( text, "V9_SUBSTACK0_USEDBYPRIMS", "FALSE" );
        put( text, "V9_SUBSTACK0_TYPE", "1" );

        for( size_t i = 0; i < m_stackEntries.size(); i++ )
            entry( text, "V9_STACK_LAYER" + std::to_string( i ) + "_", m_stackEntries[i], true );

        for( size_t i = 0; i < m_cacheEntries.size(); i++ )
            entry( text, "V9_CACHE_LAYER" + std::to_string( i ) + "_", m_cacheEntries[i],
                   m_cacheEntries[i].hasContext );

        put( text, "LAYERMASTERSTACK_V8STYLE", "0" );
        put( text, "LAYERMASTERSTACK_V8ID", m_masterId );
        put( text, "LAYERMASTERSTACK_V8NAME", "Master layer stack" );
        put( text, "LAYERMASTERSTACK_V8SHOWTOPDIELECTRIC", "FALSE" );
        put( text, "LAYERMASTERSTACK_V8SHOWBOTTOMDIELECTRIC", "FALSE" );
        put( text, "LAYERMASTERSTACK_V8ISFLEX", "FALSE" );
        put( text, "LAYERSUBSTACK_V8_0ID", m_stackId );
        put( text, "LAYERSUBSTACK_V8_0NAME", "Board Layer Stack" );
        put( text, "LAYERSUBSTACK_V8_0SHOWTOPDIELECTRIC", "FALSE" );
        put( text, "LAYERSUBSTACK_V8_0SHOWBOTTOMDIELECTRIC", "FALSE" );
        put( text, "LAYERSUBSTACK_V8_0ISFLEX", "FALSE" );
        put( text, "LAYERSUBSTACK_V8_0SERVICE", "FALSE" );
        put( text, "LAYERSUBSTACK_V8_0USEDBYPRIMS", "FALSE" );
        put( text, "LAYERSUBSTACK_V8_0TYPE", "1" );

        for( size_t i = 0; i < m_olderEntries.size(); i++ )
            entry( text, "LAYER_V8_" + std::to_string( i ), m_olderEntries[i], m_olderEntries[i].hasContext, false );

        put( text, "TOPTYPE", "3" );
        put( text, "TOPCONST", "3.500" );
        put( text, "TOPHEIGHT", "0.4mil" );
        put( text, "TOPMATERIAL", "Solder Resist" );
        put( text, "BOTTOMTYPE", "3" );
        put( text, "BOTTOMCONST", "3.500" );
        put( text, "BOTTOMHEIGHT", "0.4mil" );
        put( text, "BOTTOMMATERIAL", "Solder Resist" );
        put( text, "LAYERSTACKSTYLE", "0" );
        put( text, "SHOWTOPDIELECTRIC", "FALSE" );
        put( text, "SHOWBOTTOMDIELECTRIC", "FALSE" );
        return text;
    }

    /**
     * The layer pairs, the toggles and the layer sets, which follow the table of layers.
     *
     * Altium keeps the mechanical pairs after the copper ones in a board, and after the layer sets in a library
     * (\a aIsLibrary).
     */
    std::string Sets( bool aIsLibrary ) const
    {
        std::string text;
        std::string mechanicalPairs;

        for( size_t i = 0; i < m_plan.Pairs().size(); i++ )
        {
            const auto& [front, back] = m_plan.Pairs()[i];
            const std::string prefix = "MECHPAIR" + std::to_string( i );

            put( mechanicalPairs, prefix + "L1", "MECHANICAL" + std::to_string( front ) );
            put( mechanicalPairs, prefix + "L2", "MECHANICAL" + std::to_string( back ) );
        }

        put( text, "LAYERPAIR0LOW", "TOP" );
        put( text, "LAYERPAIR0HIGH", "BOTTOM" );
        put( text, "LAYERPAIR0DRILLGUIDE", "FALSE" );
        put( text, "LAYERPAIR0DRILLDRAWING", "FALSE" );
        put( text, "LAYERPAIR0SUBSTACK_0", m_stackId );

        if( !aIsLibrary )
            text += mechanicalPairs;

        // One character a layer of the table: every layer on, except the mechanical layers no primitive is on (the
        // first is enabled in every board, and hidden while nothing is on it, as Altium has it)
        std::string toggles;

        for( int number = 1; number <= TABLE_LAYER_COUNT; number++ )
        {
            const bool isMechanical =
                    number >= ALTIUM_FIRST_MECHANICAL && number < ALTIUM_FIRST_MECHANICAL + MECHANICAL_SLOTS;
            toggles += ( !isMechanical || isSlotShown( number - ALTIUM_FIRST_MECHANICAL + 1 ) ) ? '1' : '0';
        }

        put( text, "TOGGLELAYERS", toggles );

        for( int i = 1; i <= 16; i++ )
            put( text, "PLANE" + std::to_string( i ) + "NETNAME", "(No Net)" );

        std::string signal = "MultiLayer,TopLayer";

        for( int mid = 1; mid <= m_copperCount - 2; mid++ )
            signal += ",MidLayer" + std::to_string( mid );

        signal += ",BottomLayer";

        std::string all = "MultiLayer,TopPaste,TopOverlay,TopSolder,TopLayer";

        for( int mid = 1; mid <= m_copperCount - 2; mid++ )
            all += ",MidLayer" + std::to_string( mid );

        all += ",BottomLayer,BottomSolder,BottomOverlay,BottomPaste,DrillGuide,KeepOutLayer";

        std::string mechanical;
        std::string firstMechanical = "UNKNOWN";

        for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
        {
            if( !isSlotEnabled( slot ) )
                continue;

            mechanical += ( mechanical.empty() ? "" : "," ) + std::string( "Mechanical" ) + std::to_string( slot );

            if( firstMechanical == "UNKNOWN" )
                firstMechanical = "MECHANICAL" + std::to_string( slot );
        }

        if( !mechanical.empty() )
            all += "," + mechanical;

        all += ",DrillDrawing";

        const std::string nonSignal = "MultiLayer,TopPaste,TopOverlay,TopSolder,BottomSolder,BottomOverlay,BottomPaste,"
                                      "DrillGuide,KeepOutLayer,DrillDrawing";

        put( text, "SHOWDEFAULTSETS", "TRUE" );
        put( text, "LAYERSETSCOUNT", "5" );

        const struct
        {
            const char* name;
            std::string layers;
            std::string active;
        } sets[] = { { "&All Layers", all, "TOP" },
                     { "&Signal Layers", signal, "TOP" },
                     { "&Plane Layers", std::string(), "UNKNOWN" },
                     { "&NonSignal Layers", nonSignal, "MULTILAYER" },
                     { "&Mechanical Layers", mechanical, firstMechanical } };

        for( int i = 0; i < 5; i++ )
        {
            const std::string prefix = "LAYERSET" + std::to_string( i + 1 );
            put( text, prefix + "NAME", sets[i].name );
            put( text, prefix + "LAYERS", sets[i].layers );
            put( text, prefix + "ACTIVELAYER.7", sets[i].active );
            put( text, prefix + "ISCURRENT", "FALSE" );
            put( text, prefix + "ISLOCKED", "TRUE" );
            put( text, prefix + "FLIPBOARD", "FALSE" );
        }

        if( aIsLibrary )
            text += mechanicalPairs;

        return text;
    }

private:
    struct ENTRY
    {
        std::string                                      name;
        uint32_t                                         layerId = 0;
        std::string                                      id;
        bool                                             isUsed = false;
        bool                                             hasContext = false;
        std::vector<std::pair<std::string, std::string>> extras;
    };

    static void put( std::string& aText, const std::string& aKey, const std::string& aValue )
    {
        aText += "|" + aKey + "=" + aValue;
    }

    /// Whether mechanical layer \a aSlot is enabled: the first in every board, as in a new board of Altium's (#969),
    /// and every one that is shown
    bool isSlotEnabled( int aSlot ) const { return aSlot == 1 || isSlotShown( aSlot ); }

    /// Whether mechanical layer \a aSlot is shown: something is on it, or it is the other side of one that is used, so
    /// that a component's drawing is still seen when it is flipped (#989)
    bool isSlotShown( int aSlot ) const
    {
        if( aSlot == 1 && m_hasBodies )
            return true;

        for( const auto& [layer, slot] : m_plan.Mechanical() )
        {
            if( slot == aSlot )
                return true;
        }

        return false;
    }

    /// One layer, as the key families of the stack hold it; \a aPrefix ends where the field name starts
    void entry( std::string& aText, const std::string& aPrefix, const ENTRY& aEntry, bool aHasContext,
                bool aIsV9Context = true ) const
    {
        if( aHasContext )
        {
            // The V9 families keep an underscore before the stack's identity, the V8 family has one after the index
            const std::string contextPrefix = aIsV9Context ? aPrefix : aPrefix + "_";
            put( aText, contextPrefix + m_stackId + "CONTEXT", "0" );
            put( aText, contextPrefix + m_stackId + "USEDBYPRIMS", "FALSE" );
        }

        put( aText, aPrefix + "ID", aEntry.id );
        put( aText, aPrefix + "NAME", aEntry.name );
        put( aText, aPrefix + "LAYERID", std::to_string( aEntry.layerId ) );
        put( aText, aPrefix + "USEDBYPRIMS", aEntry.isUsed ? "TRUE" : "FALSE" );

        for( const auto& [key, value] : aEntry.extras )
            put( aText, aPrefix + key, value );
    }

    ENTRY makeEntry( int aNumber, uint32_t aLayerId, const std::string& aName ) const
    {
        ENTRY layer;
        layer.name = aName;
        layer.layerId = aLayerId;
        layer.id = guidText( m_seed + "/layer/" + aName );
        layer.isUsed = m_used.count( aNumber ) > 0;
        return layer;
    }

    std::string nameOf( int aNumber ) const
    {
        auto found = m_stack.find( aNumber );
        return found != m_stack.end() && !found->second.name.empty() ? found->second.name
                                                                     : m_plan.AltiumName( aNumber );
    }

    ENTRY solder( int aNumber ) const
    {
        ENTRY layer = makeEntry( aNumber, v7LayerId( aNumber ), nameOf( aNumber ) );
        layer.hasContext = true;
        layer.extras = { { "DIELTYPE", "3" },
                         { "DIELCONST", "3.500" },
                         { "DIELHEIGHT", "0.4mil" },
                         { "DIELMATERIAL", "Solder Resist" },
                         { "COVERLAY_EXPANSION", "0mil" } };
        return layer;
    }

    ENTRY plain( int aNumber ) const
    {
        ENTRY layer = makeEntry( aNumber, v7LayerId( aNumber ), nameOf( aNumber ) );
        layer.hasContext = true;
        return layer;
    }

    ENTRY mechanical( int aSlot ) const
    {
        const int number = ALTIUM_FIRST_MECHANICAL + aSlot - 1;
        ENTRY     layer = makeEntry( number, v7LayerId( number ), nameOf( number ) );
        layer.isUsed = isSlotShown( aSlot ) && !m_plan.IsReserved( aSlot );
        layer.extras.emplace_back( "MECHENABLED", isSlotEnabled( aSlot ) ? "TRUE" : "FALSE" );

        for( const auto& [pcbLayer, slot] : m_plan.Mechanical() )
        {
            if( slot == aSlot )
            {
                if( const char* kind = mechanicalKind( pcbLayer ) )
                    layer.extras.emplace_back( "MECHKIND", kind );
            }
        }

        return layer;
    }

    ENTRY farMechanical( int aNumber ) const // Mechanical 17 to 32
    {
        ENTRY layer = makeEntry( 0, 0x01020000u + static_cast<uint32_t>( aNumber ),
                                 "Mechanical " + std::to_string( aNumber ) );
        layer.extras.emplace_back( "MECHENABLED", "FALSE" );
        return layer;
    }

    void buildEntries()
    {
        // The copper layers and what lies between them, as the board is built from its top
        std::vector<int> copper;

        for( int layer = 1; layer <= m_copperCount - 1; layer++ )
            copper.push_back( layer );

        copper.push_back( ALTIUM_BOTTOM );

        auto copperEntry = [&]( int aNumber, int aPlacement )
        {
            ENTRY layer = plain( aNumber );
            layer.extras = { { "COPTHICK",
                               m_stack.count( aNumber ) ? m_stack.at( aNumber ).copperThickness : "1.4mil" },
                             { "COMPONENTPLACEMENT", std::to_string( aPlacement ) } };
            return layer;
        };

        m_stackEntries.push_back( plain( 35 ) );
        m_stackEntries.push_back( plain( 33 ) );
        m_stackEntries.push_back( solder( 37 ) );

        for( size_t i = 0; i < copper.size(); i++ )
        {
            const bool isTop = i == 0;
            const bool isBottom = i + 1 == copper.size();

            m_stackEntries.push_back( copperEntry( copper[i], isTop ? 1 : isBottom ? 2 : 0 ) );

            if( !isBottom )
            {
                const STACK_LAYER between = m_stack.count( copper[i] ) ? m_stack.at( copper[i] ) : STACK_LAYER();
                const int         number = static_cast<int>( i ) + 1;

                ENTRY dielectric = makeEntry( 0, 0x01040000u + static_cast<uint32_t>( number ),
                                              "Dielectric " + std::to_string( number ) );
                dielectric.hasContext = true;
                dielectric.extras = { { "DIELTYPE", "0" },
                                      { "DIELCONST", between.dielectricConstant },
                                      { "DIELHEIGHT", between.dielectricHeight },
                                      { "DIELMATERIAL", between.dielectricMaterial } };
                m_stackEntries.push_back( dielectric );
            }
        }

        m_stackEntries.push_back( solder( 38 ) );
        m_stackEntries.push_back( plain( 34 ) );
        m_stackEntries.push_back( plain( 36 ) );

        // The layers beside the stack: the editor's own, then the ones a board may switch on
        const struct
        {
            int         number;
            uint32_t    layerId;
            const char* name;
            bool        isAlwaysUsed;
        } specials[] = {
            { 74, 0x0103000Fu, "Multi-Layer", true },        { 75, 0x01030010u, "Connections", false },
            { 76, 0x01030011u, "Background", false },        { 77, 0x01030012u, "DRC Error Markers", true },
            { 0, 0x0103001Au, "DRC Detail Markers", false }, { 78, 0x01030013u, "Selections", false },
            { 79, 0x01030014u, "Visible Grid 1", false },    { 80, 0x01030015u, "Visible Grid 2", false },
            { 81, 0x01030016u, "Pad Holes", false },         { 82, 0x01030017u, "Via Holes", false },
            { 0, 0x01030018u, "Top Pad Master", false },     { 0, 0x01030019u, "Bottom Pad Master", false }
        };

        std::vector<ENTRY> specialEntries;

        for( const auto& special : specials )
        {
            ENTRY layer = makeEntry( special.number, special.layerId, special.name );
            layer.isUsed = special.isAlwaysUsed;
            specialEntries.push_back( layer );
        }

        std::vector<ENTRY> midEntries; // the mid layers the board does not have

        for( int mid = m_copperCount - 1; mid <= 30; mid++ )
        {
            ENTRY layer =
                    makeEntry( 0, 0x01000001u + static_cast<uint32_t>( mid ), "Mid-Layer " + std::to_string( mid ) );
            layer.extras = { { "COPTHICK", "1.4mil" }, { "COMPONENTPLACEMENT", "0" } };
            midEntries.push_back( layer );
        }

        std::vector<ENTRY> planeEntries;

        for( int plane = 1; plane <= 16; plane++ )
        {
            ENTRY layer = makeEntry( 0, 0x01010000u + static_cast<uint32_t>( plane ),
                                     "Internal Plane " + std::to_string( plane ) );
            layer.extras = { { "COPTHICK", "1.4mil" }, { "PULLBACKDISTANCE", "20mil" } };
            planeEntries.push_back( layer );
        }

        ENTRY drillGuide = makeEntry( 55, v7LayerId( 55 ), "Drill Guide" );
        ENTRY keepOut = makeEntry( 56, v7LayerId( 56 ), "Keep-Out Layer" );
        keepOut.isUsed = true; // the board's own region is on it
        ENTRY drillDrawing = makeEntry( 73, v7LayerId( 73 ), "Drill Drawing" );

        std::vector<ENTRY> mechanicalEntries;

        for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
            mechanicalEntries.push_back( mechanical( slot ) );

        std::vector<ENTRY> farEntries;

        for( int number = 17; number <= 32; number++ )
            farEntries.push_back( farMechanical( number ) );

        m_cacheEntries = specialEntries;

        for( const ENTRY& layer : m_stackEntries )
            m_cacheEntries.push_back( layer );

        m_cacheEntries.insert( m_cacheEntries.end(), midEntries.begin(), midEntries.end() );
        m_cacheEntries.insert( m_cacheEntries.end(), planeEntries.begin(), planeEntries.end() );
        m_cacheEntries.push_back( drillGuide );
        m_cacheEntries.push_back( keepOut );
        m_cacheEntries.insert( m_cacheEntries.end(), mechanicalEntries.begin(), mechanicalEntries.end() );
        m_cacheEntries.push_back( drillDrawing );
        m_cacheEntries.insert( m_cacheEntries.end(), farEntries.begin(), farEntries.end() );

        m_olderEntries = m_stackEntries;
        m_olderEntries.push_back( drillGuide );
        m_olderEntries.push_back( keepOut );
        m_olderEntries.insert( m_olderEntries.end(), mechanicalEntries.begin(), mechanicalEntries.end() );
        m_olderEntries.push_back( drillDrawing );

        for( int i : { 0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 4 } )
            m_olderEntries.push_back( specialEntries[i] );

        m_olderEntries.insert( m_olderEntries.end(), farEntries.begin(), farEntries.end() );
    }

    const LAYER_PLAN&                m_plan;
    int                              m_copperCount;
    const std::map<int, STACK_LAYER> m_stack;
    const std::set<int>              m_used;
    const bool                       m_hasBodies;
    std::string                      m_masterId;
    std::string                      m_stackId;
    std::string                      m_seed;
    std::vector<ENTRY>               m_stackEntries;
    std::vector<ENTRY>               m_cacheEntries;
    std::vector<ENTRY>               m_olderEntries;
};

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_LAYER_PLAN_H
