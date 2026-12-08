/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a PCB library, the primitive record
 * layouts and the fixed tails of the pad and text records, re-implemented here from reading its
 * PcbLib writer.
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

#include "altium_pcblib_writer.h"
#include "altium_pcbdoc_writer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <limits>
#include <memory>
#include <fstream>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>

#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <convert_basic_shapes_to_polygon.h>
#include <fast_float/fast_float.h>
#include <fmt/format.h>
#include <netinfo.h>
#include <font/font.h>
#include <footprint.h>
#include <io/altium/compound_file_writer.h>
#include <ki_exception.h>
#include <lseq.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <pcb_dimension.h>
#include <netclass.h>
#include <project/net_settings.h>
#include <component_classes/component_class.h>
#include <embedded_files.h>
#include <geometry/eda_angle.h>
#include <zone.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_circle.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <geometry/shape_segment.h>
#include <trigo.h>

#include <wx/filename.h>
#include <wx/mstream.h>
#include <wx/zstream.h>


namespace
{

/// An Altium coordinate is a tenth of a micro-inch
constexpr double NANOMETERS_PER_ALTIUM_UNIT = 2.54;

constexpr int RECORD_ARC = 1;
constexpr int RECORD_PAD = 2;
constexpr int RECORD_VIA = 3;
constexpr int VIA_SUBRECORD_LENGTH = 213;
constexpr int RECORD_TRACK = 4;
constexpr int RECORD_TEXT = 5;
constexpr int RECORD_FILL = 6;
constexpr int RECORD_REGION = 11;

/// Not a record of the file: the poured copper of a polygon, which a board keeps in the stream Regions6
constexpr int RECORD_POURED_REGION = 0x100 + RECORD_REGION;

/// How far the poured copper is drawn back from KiCad's fill, in nanometers: twice the worst shortfall measured against
/// the rules of the boards this was compared with (0.104 micron)
constexpr int POUR_RETREAT = 200;

/// The most a rounded corner of a keep-out's clearance band may fall short of its circle, in nanometers: the band is
/// grown by it as well, so that a chord of the corner never comes nearer the keep-out than the rule
constexpr int KEEP_OUT_ARC_ERROR = 500;

constexpr int ALTIUM_TOP = 1;
constexpr int ALTIUM_BOTTOM = 32;
constexpr int ALTIUM_MULTI_LAYER = 74;
constexpr int ALTIUM_KEEP_OUT_LAYER = 56;
constexpr int ALTIUM_FIRST_MECHANICAL = 57;
constexpr int MECHANICAL_SLOTS = 16;

constexpr int PAD_SHAPE_CIRCLE = 1;
constexpr int PAD_SHAPE_RECT = 2;
constexpr int PAD_SHAPE_OCTAGON = 3;
constexpr int PAD_SHAPE_ROUND_RECT = 9;

constexpr int PAD_MODE_SIMPLE = 0;
constexpr int PAD_MODE_TOP_MIDDLE_BOTTOM = 1;
constexpr int PAD_MODE_FULL_STACK = 2;

constexpr int MODE_RULE = 1;
constexpr int MODE_MANUAL = 2;

constexpr uint16_t FLAGS_SAVED_UNLOCKED = 0x000C;
constexpr uint16_t FLAG_TENT_TOP = 0x0020;
constexpr uint16_t FLAG_TENT_BOTTOM = 0x0040;
constexpr uint16_t FLAG_KEEPOUT = 0x0200;

constexpr int MAX_STRING_LENGTH = 255;


int32_t toAltium( int aNanometers )
{
    return static_cast<int32_t>( std::lround( aNanometers / NANOMETERS_PER_ALTIUM_UNIT ) );
}


double toAltiumDouble( double aNanometers )
{
    return aNanometers / NANOMETERS_PER_ALTIUM_UNIT;
}


/// A growing little-endian byte buffer
class BYTES
{
public:
    BYTES& U8( uint32_t aValue )
    {
        m_bytes.push_back( static_cast<uint8_t>( aValue ) );
        return *this;
    }

    BYTES& U16( uint32_t aValue )
    {
        U8( aValue );
        U8( aValue >> 8 );
        return *this;
    }

    BYTES& U32( uint32_t aValue )
    {
        U16( aValue );
        U16( aValue >> 16 );
        return *this;
    }

    BYTES& I32( int32_t aValue ) { return U32( static_cast<uint32_t>( aValue ) ); }

    BYTES& F64( double aValue )
    {
        uint64_t bits;
        std::memcpy( &bits, &aValue, sizeof( bits ) );
        U32( static_cast<uint32_t>( bits ) );
        U32( static_cast<uint32_t>( bits >> 32 ) );
        return *this;
    }

    BYTES& Raw( const std::vector<uint8_t>& aBytes )
    {
        m_bytes.insert( m_bytes.end(), aBytes.begin(), aBytes.end() );
        return *this;
    }

    BYTES& Raw( const uint8_t* aBytes, size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aBytes, aBytes + aCount );
        return *this;
    }

    BYTES& Zeros( size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aCount, 0 );
        return *this;
    }

    /// A subrecord: its length, then its bytes
    BYTES& Block( const std::vector<uint8_t>& aPayload )
    {
        U32( static_cast<uint32_t>( aPayload.size() ) );
        return Raw( aPayload );
    }

    size_t Size() const { return m_bytes.size(); }

    const std::vector<uint8_t>& Data() const { return m_bytes; }

private:
    std::vector<uint8_t> m_bytes;
};


/// The bytes of a string as Altium's single-byte records hold them: Latin-1, anything else a question mark
std::string latin1( const wxString& aText )
{
    std::string text;

    for( wxUniChar character : aText )
    {
        unsigned long code = character.GetValue();
        text.push_back( code < 256 ? static_cast<char>( code ) : '?' );

        if( text.size() >= MAX_STRING_LENGTH )
            break;
    }

    return text;
}


bool isLatin1( const wxString& aText )
{
    for( wxUniChar character : aText )
    {
        if( character.GetValue() > 255 )
            return false;
    }

    return true;
}


/// A string block: the length of the block, a length byte and the characters
std::vector<uint8_t> stringBlock( const wxString& aText )
{
    std::string text = latin1( aText );
    BYTES       block;
    block.U32( static_cast<uint32_t>( text.size() + 1 ) );
    block.U8( static_cast<uint32_t>( text.size() ) );
    block.Raw( reinterpret_cast<const uint8_t*>( text.data() ), text.size() );
    return block.Data();
}


/// A property block: the length, then the text and a terminating zero
std::vector<uint8_t> propertyBlock( const std::string& aText )
{
    BYTES block;
    block.U32( static_cast<uint32_t>( aText.size() + 1 ) );
    block.Raw( reinterpret_cast<const uint8_t*>( aText.data() ), aText.size() );
    block.U8( 0 );
    return block.Data();
}


/// The name of an Altium layer in a region's V7_LAYER property
std::string altiumLayerName( int aLayer )
{
    if( aLayer == ALTIUM_TOP )
        return "TOP";

    if( aLayer > ALTIUM_TOP && aLayer < ALTIUM_BOTTOM )
        return "MID" + std::to_string( aLayer - 1 );

    switch( aLayer )
    {
    case 32: return "BOTTOM";
    case 33: return "TOPOVERLAY";
    case 34: return "BOTTOMOVERLAY";
    case 35: return "TOPPASTE";
    case 36: return "BOTTOMPASTE";
    case 37: return "TOPSOLDER";
    case 38: return "BOTTOMSOLDER";
    case 56: return "KEEPOUT";
    case 74: return "MULTILAYER";
    default: break;
    }

    if( aLayer >= ALTIUM_FIRST_MECHANICAL && aLayer < ALTIUM_FIRST_MECHANICAL + MECHANICAL_SLOTS )
        return "MECHANICAL" + std::to_string( aLayer - ALTIUM_FIRST_MECHANICAL + 1 );

    return "MULTILAYER";
}


/// The layer id every primitive tail repeats, in the numbering of Altium Designer 17 and later
uint32_t v7LayerId( int aLayer )
{
    if( aLayer == 32 )
        return 0x0100FFFFu;

    if( aLayer >= 1 && aLayer <= 31 )
        return 0x01000000u + static_cast<uint32_t>( aLayer );

    if( aLayer >= 39 && aLayer <= 54 )
        return 0x01010000u + static_cast<uint32_t>( aLayer - 38 );

    if( aLayer >= 57 && aLayer <= 72 )
        return 0x01020000u + static_cast<uint32_t>( aLayer - 56 );

    switch( aLayer )
    {
    case 33: return 0x01030006u;
    case 34: return 0x01030007u;
    case 35: return 0x01030008u;
    case 36: return 0x01030009u;
    case 37: return 0x0103000Au;
    case 38: return 0x0103000Bu;
    case 55: return 0x0103000Cu;
    case 56: return 0x0103000Du;
    case 73: return 0x0103000Eu;
    default: return 0x0103000Fu;
    }
}


constexpr PCB_LAYER_ID USER_LAYERS[MECHANICAL_SLOTS] = { User_1,  User_2,  User_3,  User_4,  User_5,  User_6,
                                                         User_7,  User_8,  User_9,  User_10, User_11, User_12,
                                                         User_13, User_14, User_15, User_16 };


/// The kind Altium gives a mechanical layer that stands for a KiCad technical layer; the reader's inverse
const char* mechanicalKind( PCB_LAYER_ID aLayer )
{
    switch( aLayer )
    {
    case F_Fab: return "AssemblyTop";
    case B_Fab: return "AssemblyBottom";
    case F_CrtYd: return "CourtyardTop";
    case B_CrtYd: return "CourtyardBottom";
    case F_Adhes: return "GluePointsTop";
    case B_Adhes: return "GluePointsBottom";
    case Cmts_User: return "AssemblyNotes";
    case Dwgs_User: return "Dimensions";
    case Edge_Cuts: return "Board";
    default: return nullptr;
    }
}


/// The layers of the layer table, as Altium numbers them: the 72 of a board, then the ten it keeps beside them
constexpr int TABLE_LAYER_COUNT = 82;

/// The name Altium gives layer \a aNumber of the table
std::string defaultLayerName( int aNumber )
{
    static const char* const special[] = { "Drill Drawing",     "Multi-Layer", "Connections",    "Background",
                                           "DRC Error Markers", "Selections",  "Visible Grid 1", "Visible Grid 2",
                                           "Pad Holes",         "Via Holes" };

    if( aNumber == 1 )
        return "Top Layer";

    if( aNumber < 32 )
        return "Mid-Layer " + std::to_string( aNumber - 1 );

    switch( aNumber )
    {
    case 32: return "Bottom Layer";
    case 33: return "Top Overlay";
    case 34: return "Bottom Overlay";
    case 35: return "Top Paste";
    case 36: return "Bottom Paste";
    case 37: return "Top Solder";
    case 38: return "Bottom Solder";
    case 55: return "Drill Guide";
    case 56: return "Keep-Out Layer";
    default: break;
    }

    if( aNumber < 55 )
        return "Internal Plane " + std::to_string( aNumber - 38 );

    if( aNumber <= 72 )
        return "Mechanical " + std::to_string( aNumber - 56 );

    return special[aNumber - 73];
}


/// What a board says about one layer of its stackup, in the strings the layer table holds them
struct STACK_LAYER
{
    std::string name;
    std::string copperThickness = "1.4mil";
    std::string dielectricHeight = "12.6mil";
    std::string dielectricConstant = "4.800";
    std::string dielectricMaterial = "FR-4";
};


/**
 * Which Altium layer each KiCad layer is written on. The copper and technical layers have fixed numbers;
 * User_n is the nth mechanical layer, which is where the reader looks for it; the courtyard, assembly and
 * other layers with a kind take the mechanical layers that are left, and the layer table says which kind each is.
 */
class LAYER_PLAN
{
public:
    explicit LAYER_PLAN( const std::set<PCB_LAYER_ID>& aUsed )
    {
        std::set<int> taken;

        for( PCB_LAYER_ID layer : aUsed )
        {
            for( int slot = 1; slot <= MECHANICAL_SLOTS; slot++ )
            {
                if( USER_LAYERS[slot - 1] == layer )
                {
                    m_mechanical[layer] = slot;
                    taken.insert( slot );
                }
            }
        }

        int slot = 1;

        for( PCB_LAYER_ID layer : aUsed )
        {
            if( !mechanicalKind( layer ) )
                continue;

            while( slot <= MECHANICAL_SLOTS && taken.count( slot ) )
                slot++;

            if( slot > MECHANICAL_SLOTS )
                break;

            m_mechanical[layer] = slot;
            taken.insert( slot );
        }
    }

    const std::map<PCB_LAYER_ID, int>& Mechanical() const { return m_mechanical; }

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
    std::string LayerTable( int aCopperCount = 0, const std::map<int, STACK_LAYER>* aStack = nullptr,
                            bool aHasBodies = false ) const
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

        // The 3D bodies are on the first mechanical layer, whatever else is
        if( aHasBodies )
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
            std::string name = defaultLayerName( number );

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
    std::map<PCB_LAYER_ID, int> m_mechanical;
};


/// The fixed part of a pad's fifth subrecord from offset 61 on, as Altium writes a pad of a library
const uint8_t PAD_TAIL_TEMPLATE[141] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x04, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x40,
    0x0D, 0x03, 0x00, 0x40, 0x0D, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F,
    0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x40, 0x9C, 0x00, 0x00, 0x00, 0x64, 0x9A, 0x92, 0x26, 0x10, 0xC7, 0xE4,
    0x41, 0xA3, 0x2B, 0x29, 0x17, 0xA5, 0x35, 0x2E, 0x67, 0x7F, 0xAB, 0x21, 0x20, 0xC3, 0x0B, 0x32, 0x47, 0xAD,
    0xCE, 0x6C, 0xB7, 0xB8, 0xC9, 0x7E, 0x68, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF,
    0x7F, 0x00, 0x01, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

constexpr int PAD_TAIL_START = 61;
constexpr int PAD_FIFTH_SUBRECORD_LENGTH = 202;

/// A text record's first subrecord, as Altium writes a stroke font string; the fields are written over it
const uint8_t TEXT_TEMPLATE[252] = {
    0x21, 0x0C, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x50,
    0x8E, 0xF4, 0xFF, 0x80, 0x1A, 0x06, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x46, 0x40, 0x00,
    0x40, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00,
    0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xCE, 0xE5,
    0x29, 0x00, 0x7F, 0x52, 0x07, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x37, 0xA0, 0x00, 0x20, 0x0B, 0x20,
    0x00, 0x40, 0x0D, 0x03, 0x00, 0x40, 0x0D, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x41,
    0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00, 0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x06, 0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x8E, 0xF4, 0xFF
};


void putI32( std::vector<uint8_t>& aBytes, size_t aOffset, int32_t aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


void putU16( std::vector<uint8_t>& aBytes, size_t aOffset, uint16_t aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


void putF64( std::vector<uint8_t>& aBytes, size_t aOffset, double aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


/// Where a pad is in its footprint
VECTOR2I padPosition( const PAD& aPad )
{
    const FOOTPRINT* parent = aPad.GetParentFootprint();

    if( !parent )
        return aPad.GetPosition();

    VECTOR2I relative = aPad.GetPosition() - parent->GetPosition();
    RotatePoint( relative, -parent->GetOrientation() );
    return relative;
}


/// The first thirteen bytes every primitive starts with
void commonHeader( BYTES& aBytes, int aLayer, uint16_t aFlags, uint16_t aNet = 0xFFFF, uint16_t aComponent = 0xFFFF,
                   uint16_t aPolygon = 0xFFFF )
{
    aBytes.U8( static_cast<uint32_t>( aLayer ) );
    aBytes.U16( aFlags );
    aBytes.U16( aNet );        // 0xFFFF: none
    aBytes.U16( aPolygon );    // polygon: 0xFFFF is none
    aBytes.U16( aComponent );  // 0xFFFF: none
    aBytes.U32( 0xFFFFFFFFu ); // reserved
}


/**
 * Where the board is moved to before it is written, in the coordinates of the board: the same for every point, so a
 * board lies in the quadrant Altium's own boards lie in (both coordinates positive) and not where KiCad's page puts
 * it, which is y positive downward and so negative in Altium. Library footprints are written where they are.
 */
VECTOR2I g_exportShift( 0, 0 );

int shiftedX( int aNanometers )
{
    return aNanometers + g_exportShift.x;
}

int shiftedY( int aNanometers )
{
    return aNanometers + g_exportShift.y;
}


VECTOR2I altiumPoint( const VECTOR2I& aPoint )
{
    return VECTOR2I( toAltium( shiftedX( aPoint.x ) ), -toAltium( shiftedY( aPoint.y ) ) );
}


void writePoint( BYTES& aBytes, const VECTOR2I& aPoint )
{
    VECTOR2I point = altiumPoint( aPoint );
    aBytes.I32( point.x ).I32( point.y );
}


/// A deterministic stand-in for the identity every pad carries
void fillIdentity( uint8_t* aBytes, size_t aCount, const std::string& aSeed )
{
    uint64_t state = 1469598103934665603ull;

    for( char character : aSeed )
    {
        state ^= static_cast<uint8_t>( character );
        state *= 1099511628211ull;
    }

    for( size_t i = 0; i < aCount; i++ )
    {
        state ^= state >> 13;
        state *= 0x9E3779B97F4A7C15ull;
        state ^= state >> 29;
        aBytes[i] = static_cast<uint8_t>( state >> 24 );
    }

    if( aCount >= 16 )
    {
        aBytes[6] = ( aBytes[6] & 0x0F ) | 0x40;
        aBytes[8] = ( aBytes[8] & 0x3F ) | 0x80;
    }
}


/// What a pad has on one copper layer, in the terms Altium writes it
struct PAD_LAYER
{
    VECTOR2I size;
    VECTOR2I offset;
    int      shape = PAD_SHAPE_CIRCLE; ///< the base shape
    int      alternateShape = PAD_SHAPE_CIRCLE;
    int      cornerRadius = 0; ///< percent, 100 = round
};


/// Whether a pad is custom of no anchor size, in copper alone, whatever pads it is beside
bool isCopperExtensionShape( const PAD& aPad )
{
    return aPad.GetAttribute() == PAD_ATTRIB::SMD && aPad.GetShape( PADSTACK::ALL_LAYERS ) == PAD_SHAPE::CUSTOM
           && aPad.GetSize( PADSTACK::ALL_LAYERS ).x <= 2 && aPad.GetSize( PADSTACK::ALL_LAYERS ).y <= 2
           && aPad.GetLayerSet().count() == 1;
}


class WRITER
{
public:
    WRITER( std::map<wxString, int>& aLosses, const LAYER_PLAN& aPlan ) :
            m_losses( aLosses ),
            m_plan( aPlan )
    {
    }

    /// The footprint's Data stream and how many primitives it holds
    std::vector<uint8_t> FootprintData( const FOOTPRINT& aFootprint, int& aPrimitiveCount,
                                        std::vector<wxString>& aWideStrings, std::vector<int>& aPadRecordIndices );

    /// The records of one kind a board holds, as the stream of that kind
    struct RECORD_STREAM
    {
        BYTES bytes;
        int   count = 0;
    };

    /**
     * Write a board's primitives rather than a footprint's: positions are the board's, every primitive says which net
     * and component it belongs to, and each kind of record has a stream of its own.
     *
     * @param aNetIndex maps a KiCad net code to the index of the net in the file's net table
     */
    void SetBoardMode( const std::map<int, int>& aNetIndex )
    {
        m_isBoard = true;
        m_netIndex = aNetIndex;
    }

    /// A footprint's content as a board holds it, owned by component \a aComponent
    void BoardFootprint( const FOOTPRINT& aFootprint, uint16_t aComponent );

    /// Who the next primitives belong to
    void SetOwner( uint16_t aNet, uint16_t aComponent, bool aIsLocked = false )
    {
        m_net = aNet;
        m_component = aComponent;
        m_isLocked = aIsLocked;
    }

    /// The polygon the next primitives are the poured copper of
    void SetPolygon( uint16_t aPolygon ) { m_polygon = aPolygon; }

    /**
     * Write the poured copper of a polygon: a region for each island, with the holes it has, on the polygon named by
     * SetPolygon(). A board keeps these in the stream Regions6, whose vertices are the plain kind, not the arcs of a
     * shape-based region.
     */
    void writePouredRegion( const SHAPE_POLY_SET& aFill, int aLayer )
    {
        m_isPour = true;
        writeRegion( aFill, aLayer );
        m_isPour = false;
    }

    uint16_t NetOf( int aNetCode ) const
    {
        auto found = m_netIndex.find( aNetCode );
        return found == m_netIndex.end() ? uint16_t( 0xFFFF ) : static_cast<uint16_t>( found->second );
    }

    std::map<int, RECORD_STREAM>& Streams() { return m_streams; }
    const std::vector<wxString>&  WideStrings() const { return m_wideStrings; }

    void writePad( const PAD& aPad );
    void writeVia( const PCB_VIA& aVia );
    void writeShape( const PCB_SHAPE& aShape );
    void writeText( const BOARD_ITEM& aItem, const EDA_TEXT& aText, int aLayer, bool aIsDesignator, bool aIsComment );
    void writeTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth, int aLayer );
    void writeArcShape( const SHAPE_ARC& aArc, int aWidth, int aLayer );
    void writeRuleArea( const ZONE& aZone );
    void writeRegion( const SHAPE_POLY_SET& aPolygons, int aLayer, const PAD* aAnchorPad = nullptr,
                      int aKeepoutRestrictions = -1, bool aIsBoardCutout = false, int aRegionKind = 0 );
    void loss( const wxString& aReason, int aCount = 1 ) { m_losses[aReason] += aCount; }

private:
    void writeFootprintContent( const FOOTPRINT& aFootprint );

    /// The header every primitive starts with, owned as the board says
    void header( BYTES& aBytes, int aLayer, uint16_t aFlags ) const
    {
        commonHeader( aBytes, aLayer, m_isLocked ? static_cast<uint16_t>( aFlags & ~0x0004 ) : aFlags, m_net,
                      m_component, m_polygon );
    }

    /// Where a pad is, in its footprint for a library and on the board for a board
    VECTOR2I positionOf( const PAD& aPad ) const { return m_isBoard ? aPad.GetPosition() : padPosition( aPad ); }

    EDA_ANGLE orientationOf( const PAD& aPad ) const
    {
        return m_isBoard ? aPad.GetOrientation() : aPad.GetFPRelativeOrientation();
    }

    /// Add a whole record to the stream of its kind
    void emitRecord( int aRecordType, const std::vector<uint8_t>& aBytes )
    {
        RECORD_STREAM& stream = m_isBoard ? m_streams[aRecordType] : m_libraryStream;
        stream.bytes.Raw( aBytes );
        stream.count++;
    }

    /// A pad of copper alone, of no size, that carries the number of another pad: what the reader makes of copper
    /// drawn over a pad
    bool isCopperExtension( const PAD& aPad ) const;

    /// Its copper as tracks, arcs and regions, which the reader folds back into a pad of that number
    void writeCopperExtension( const PAD& aPad );
    void writeArc( const VECTOR2I& aCenter, int aRadius, double aStartAngle, double aEndAngle, int aWidth, int aLayer );
    void writeFill( const VECTOR2I& aCorner1, const VECTOR2I& aCorner2, int aLayer );

    /// The vertex of \a aOutline the reader will pair \a aPad with: its nearest numbered pad inside the outline
    int startVertex( const SHAPE_LINE_CHAIN& aOutline, const PAD& aPad ) const;

    const FOOTPRINT* m_footprint = nullptr;

    PAD_LAYER padLayer( const PAD& aPad, PCB_LAYER_ID aLayer, bool& aIsOutline ) const;

    bool                         m_isBoard = false;
    RECORD_STREAM                m_libraryStream;
    std::map<int, RECORD_STREAM> m_streams;
    std::map<int, int>           m_netIndex;
    uint16_t                     m_net = 0xFFFF;
    uint16_t                     m_component = 0xFFFF;
    uint16_t                     m_polygon = 0xFFFF;
    bool                         m_isLocked = false;
    bool                         m_isPour = false;
    std::vector<wxString>        m_wideStrings;
    std::vector<int>             m_padRecordIndices;
    std::string              m_footprintName;
    int                      m_padIndex = 0;
    std::map<wxString, int>& m_losses;
    const LAYER_PLAN&        m_plan;
};


PAD_LAYER WRITER::padLayer( const PAD& aPad, PCB_LAYER_ID aLayer, bool& aIsOutline ) const
{
    PAD_LAYER result;
    result.size = aPad.GetSize( aLayer );
    result.offset = aPad.GetOffset( aLayer );

    switch( aPad.GetShape( aLayer ) )
    {
    case PAD_SHAPE::RECTANGLE:
        result.shape = PAD_SHAPE_RECT;
        result.alternateShape = PAD_SHAPE_RECT;
        break;

    case PAD_SHAPE::CIRCLE:
    case PAD_SHAPE::OVAL:
        result.shape = PAD_SHAPE_CIRCLE;
        result.alternateShape = PAD_SHAPE_CIRCLE;
        result.cornerRadius = 100;
        break;

    case PAD_SHAPE::ROUNDRECT:
        result.shape = PAD_SHAPE_CIRCLE;
        result.alternateShape = PAD_SHAPE_ROUND_RECT;
        result.cornerRadius =
                std::clamp( static_cast<int>( std::lround( aPad.GetRoundRectRadiusRatio( aLayer ) * 200.0 ) ), 0, 100 );
        break;

    case PAD_SHAPE::CHAMFERED_RECT:
        if( aPad.GetChamferPositions( aLayer ) == RECT_CHAMFER_ALL
            && std::abs( aPad.GetChamferRectRatio( aLayer ) - 0.25 ) < 1e-3 )
        {
            result.shape = PAD_SHAPE_OCTAGON;
            result.alternateShape = PAD_SHAPE_OCTAGON;
        }
        else
        {
            aIsOutline = true;
        }

        break;

    default: aIsOutline = true; break;
    }

    return result;
}


void WRITER::writeTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth, int aLayer )
{
    BYTES body;
    header( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aStart );
    writePoint( body, aEnd );
    body.I32( toAltium( aWidth ) );
    body.U16( 0 ); // sub-polygon
    body.I32( 0 ); // solder mask expansion
    body.U16( 0 ); // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    emitRecord( RECORD_TRACK, BYTES().U8( RECORD_TRACK ).Block( body.Data() ).Data() );
}


void WRITER::writeArc( const VECTOR2I& aCenter, int aRadius, double aStartAngle, double aEndAngle, int aWidth,
                       int aLayer )
{
    BYTES body;
    header( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aCenter );
    body.I32( toAltium( aRadius ) );
    body.F64( aStartAngle );
    body.F64( aEndAngle );
    body.I32( toAltium( aWidth ) );
    body.U16( 0 ); // sub-polygon
    body.I32( 0 ); // solder mask expansion
    body.U8( 0 );  // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    emitRecord( RECORD_ARC, BYTES().U8( RECORD_ARC ).Block( body.Data() ).Data() );
}


void WRITER::writeArcShape( const SHAPE_ARC& aArc, int aWidth, int aLayer )
{
    VECTOR2I center = aArc.GetCenter();
    VECTOR2I start = aArc.GetP0();
    VECTOR2I end = aArc.GetP1();
    VECTOR2I mid = aArc.GetArcMid();

    // Altium measures angles counter-clockwise on a page whose y axis points up, and draws from the start angle to
    // the end angle that way
    auto angleOf = []( const VECTOR2I& aPoint, const VECTOR2I& aCenter )
    {
        double degrees = RAD2DEG( std::atan2( -static_cast<double>( aPoint.y - aCenter.y ),
                                              static_cast<double>( aPoint.x - aCenter.x ) ) );
        return degrees < 0 ? degrees + 360.0 : degrees;
    };

    double startAngle = angleOf( start, center );
    double endAngle = angleOf( end, center );
    double midAngle = angleOf( mid, center );

    // The mid point lies between the two ends on the way from the first to the second; if that way is
    // counter-clockwise the arc starts at the first end, otherwise at the second
    auto isBetween = []( double aFrom, double aTo, double aAngle )
    {
        double span = std::fmod( aTo - aFrom + 720.0, 360.0 );
        double reach = std::fmod( aAngle - aFrom + 720.0, 360.0 );
        return reach <= span;
    };

    if( !isBetween( startAngle, endAngle, midAngle ) )
        std::swap( startAngle, endAngle );

    writeArc( center, aArc.GetRadius(), startAngle, endAngle, aWidth, aLayer );
}


void WRITER::writeFill( const VECTOR2I& aCorner1, const VECTOR2I& aCorner2, int aLayer )
{
    BYTES body;
    header( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aCorner1 );
    writePoint( body, aCorner2 );
    body.F64( 0.0 );
    body.I32( 0 ); // solder mask expansion
    body.U8( 0 );  // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    emitRecord( RECORD_FILL, BYTES().U8( RECORD_FILL ).Block( body.Data() ).Data() );
}


int WRITER::startVertex( const SHAPE_LINE_CHAIN& aOutline, const PAD& aPad ) const
{
    if( !m_footprint )
        return 0;

    // The reader gives a region to the numbered pad closest to the region's first vertex among those whose centre is
    // inside it, so the region starts at the vertex that makes this pad the one
    SHAPE_POLY_SET outlinePolygon;
    outlinePolygon.AddOutline( aOutline );

    std::vector<VECTOR2I> rivals;

    for( const PAD* other : m_footprint->Pads() )
    {
        if( other != &aPad && !other->GetNumber().IsEmpty() && outlinePolygon.Contains( other->GetPosition(), -1, 0 ) )
            rivals.push_back( other->GetPosition() );
    }

    auto distanceSquared = []( const VECTOR2I& aLeft, const VECTOR2I& aRight )
    {
        double dx = aLeft.x - aRight.x;
        double dy = aLeft.y - aRight.y;
        return dx * dx + dy * dy;
    };

    int    best = -1;
    double bestDistance = std::numeric_limits<double>::max();
    int    nearest = 0;
    double nearestDistance = std::numeric_limits<double>::max();

    for( int i = 0; i < aOutline.PointCount(); i++ )
    {
        double own = distanceSquared( aOutline.CPoint( i ), aPad.GetPosition() );
        bool   isOwn = true;

        for( const VECTOR2I& rival : rivals )
            isOwn = isOwn && own < distanceSquared( aOutline.CPoint( i ), rival );

        if( own < nearestDistance )
        {
            nearestDistance = own;
            nearest = i;
        }

        if( isOwn && own < bestDistance )
        {
            bestDistance = own;
            best = i;
        }
    }

    if( best < 0 )
    {
        const_cast<WRITER*>( this )->loss( wxS( "custom pad outline no vertex of which is nearest to the pad" ) );
        return nearest;
    }

    return best;
}


void WRITER::writeRegion( const SHAPE_POLY_SET& aPolygons, int aLayer, const PAD* aAnchorPad, int aKeepoutRestrictions,
                          bool aIsBoardCutout, int aRegionKind )
{
    for( int outlineIndex = 0; outlineIndex < aPolygons.OutlineCount(); outlineIndex++ )
    {
        const SHAPE_LINE_CHAIN& outline = aPolygons.COutline( outlineIndex );

        if( outline.PointCount() < 3 )
            continue;

        const int first = aAnchorPad ? startVertex( outline, *aAnchorPad ) : 0;

        BYTES body;
        header( body, aLayer, aKeepoutRestrictions >= 0 ? FLAGS_SAVED_UNLOCKED | FLAG_KEEPOUT : FLAGS_SAVED_UNLOCKED );
        body.U8( 0 );
        body.U16( static_cast<uint32_t>( aPolygons.HoleCount( outlineIndex ) ) );
        body.U8( 0 ).U8( 0 );

        std::string properties = "V7_LAYER=" + altiumLayerName( aLayer )
                                 + "|NAME= |KIND=" + std::to_string( aRegionKind )
                                 + "|SUBPOLYINDEX=65535|UNIONINDEX=0|ARCRESOLUTION=0.5mil|CAVITYHEIGHT=0mil";

        // A board keeps its regions in the stream of shape-based regions, whose outline vertices carry arcs
        properties += m_isBoard && !m_isPour ? "|ISSHAPEBASED=TRUE" : "|ISSHAPEBASED=FALSE";

        if( aIsBoardCutout )
            properties += "|ISBOARDCUTOUT=TRUE";

        if( aKeepoutRestrictions >= 0 )
            properties += "|KEEPOUTRESTRICTIONS=" + std::to_string( aKeepoutRestrictions );

        body.Raw( propertyBlock( properties ) );

        auto writeOutlineVertices = [&]( const SHAPE_LINE_CHAIN& aChain )
        {
            body.U32( static_cast<uint32_t>( aChain.PointCount() ) );

            // The count leaves out the closing vertex, which repeats the first
            for( int i = 0; i <= aChain.PointCount(); i++ )
            {
                VECTOR2I point = altiumPoint( aChain.CPoint( ( i + first ) % aChain.PointCount() ) );
                body.U8( 0 ).I32( point.x ).I32( point.y ).I32( 0 ).I32( 0 ).I32( 0 ).F64( 0.0 ).F64( 0.0 );
            }
        };

        auto writeVertices = [&]( const SHAPE_LINE_CHAIN& aChain )
        {
            body.U32( static_cast<uint32_t>( aChain.PointCount() ) );

            for( int i = 0; i < aChain.PointCount(); i++ )
            {
                VECTOR2I point = aChain.CPoint( ( i + ( &aChain == &outline ? first : 0 ) ) % aChain.PointCount() );
                body.F64( toAltiumDouble( shiftedX( point.x ) ) );
                body.F64( -toAltiumDouble( shiftedY( point.y ) ) );
            }
        };

        if( m_isBoard && !m_isPour )
            writeOutlineVertices( outline );
        else
            writeVertices( outline );

        for( int holeIndex = 0; holeIndex < aPolygons.HoleCount( outlineIndex ); holeIndex++ )
            writeVertices( aPolygons.CHole( outlineIndex, holeIndex ) );

        emitRecord( m_isPour ? RECORD_POURED_REGION : RECORD_REGION,
                    BYTES().U8( RECORD_REGION ).Block( body.Data() ).Data() );
    }
}


void WRITER::writeVia( const PCB_VIA& aVia )
{
    PCB_LAYER_ID top = F_Cu;
    PCB_LAYER_ID bottom = B_Cu;
    aVia.LayerPair( &top, &bottom );

    const int topAltium = m_plan.Altium( top );
    const int bottomAltium = m_plan.Altium( bottom );

    if( topAltium == 0 || bottomAltium == 0 )
    {
        loss( wxS( "via on a layer with no Altium counterpart" ) );
        return;
    }

    if( aVia.GetViaType() == VIATYPE::MICROVIA )
        loss( wxS( "microvia written as a blind via" ) );

    int mode = PAD_MODE_SIMPLE;

    if( aVia.Padstack().Mode() == PADSTACK::MODE::FRONT_INNER_BACK )
        mode = PAD_MODE_TOP_MIDDLE_BOTTOM;
    else if( aVia.Padstack().Mode() == PADSTACK::MODE::CUSTOM )
        mode = PAD_MODE_FULL_STACK;

    // The land on each slot of Altium's padstack: the top, the thirty mid layers, the bottom
    std::array<int, 32> lands;
    lands.fill( aVia.GetWidth( PADSTACK::ALL_LAYERS ) );

    if( mode == PAD_MODE_TOP_MIDDLE_BOTTOM )
    {
        lands.fill( aVia.GetWidth( PADSTACK::INNER_LAYERS ) );
        lands[0] = aVia.GetWidth( F_Cu );
        lands[31] = aVia.GetWidth( B_Cu );
    }
    else if( mode == PAD_MODE_FULL_STACK )
    {
        for( PCB_LAYER_ID layer : LSET::AllCuMask() )
        {
            const int altium = m_plan.Altium( layer );

            if( altium >= 1 && altium <= 32 )
                lands[altium - 1] = aVia.GetWidth( layer );
        }
    }

    uint16_t flags = FLAGS_SAVED_UNLOCKED;

    if( aVia.IsTented( F_Cu ) )
        flags |= FLAG_TENT_TOP;

    if( aVia.IsTented( B_Cu ) )
        flags |= FLAG_TENT_BOTTOM;

    std::vector<uint8_t> record( VIA_SUBRECORD_LENGTH, 0 );

    {
        BYTES head;
        header( head, ALTIUM_MULTI_LAYER, flags );
        writePoint( head, aVia.GetPosition() );
        head.I32( toAltium( lands[0] ) ).I32( toAltium( aVia.GetDrillValue() ) );
        head.U8( static_cast<uint32_t>( topAltium ) ).U8( static_cast<uint32_t>( bottomAltium ) );
        std::copy( head.Data().begin(), head.Data().end(), record.begin() );
    }

    // What Altium holds in the rest of a via the reader does not look at: the thermal relief to a plane
    putI32( record, 32, toAltium( 254000 ) ); // air gap, 10 mil
    record[36] = 4;                           // conductors
    putI32( record, 38, toAltium( 254000 ) ); // conductor width, 10 mil
    putI32( record, 42, toAltium( 508000 ) );
    putI32( record, 46, toAltium( 508000 ) );
    record[74] = static_cast<uint8_t>( mode );

    for( int slot = 0; slot < 32; slot++ )
        putI32( record, 75 + 4 * slot, toAltium( lands[slot] ) );

    emitRecord( RECORD_VIA, BYTES().U8( RECORD_VIA ).Block( record ).Data() );
}


bool WRITER::isCopperExtension( const PAD& aPad ) const
{
    if( aPad.GetAttribute() != PAD_ATTRIB::SMD || aPad.GetShape( PADSTACK::ALL_LAYERS ) != PAD_SHAPE::CUSTOM
        || aPad.GetNumber().IsEmpty() || aPad.GetSize( PADSTACK::ALL_LAYERS ).x > 2
        || aPad.GetSize( PADSTACK::ALL_LAYERS ).y > 2 || ( aPad.GetLayerSet() & ~LSET::AllCuMask() ).any()
        || aPad.GetLayerSet().count() != 1 )
    {
        return false;
    }

    if( !m_footprint )
        return false;

    for( const PAD* other : m_footprint->Pads() )
    {
        if( other != &aPad && other->GetNumber() == aPad.GetNumber() && !isCopperExtensionShape( *other ) )
            return true;
    }

    return false;
}


void WRITER::writeCopperExtension( const PAD& aPad )
{
    const PCB_LAYER_ID layer = aPad.GetLayerSet().Seq().front();
    SHAPE_POLY_SET     filled;

    for( const std::shared_ptr<PCB_SHAPE>& primitive : aPad.GetPrimitives( PADSTACK::ALL_LAYERS ) )
    {
        std::unique_ptr<PCB_SHAPE> moved( static_cast<PCB_SHAPE*>( primitive->Clone() ) );
        moved->Rotate( VECTOR2I( 0, 0 ), orientationOf( aPad ) );
        moved->Move( positionOf( aPad ) );
        moved->SetLayer( layer );

        if( moved->IsAnyFill() || moved->GetShape() == SHAPE_T::POLY )
            moved->TransformShapeToPolygon( filled, layer, 0, 1000, ERROR_INSIDE );
        else
            writeShape( *moved );
    }

    filled.Simplify();
    writeRegion( filled, m_plan.Altium( layer ) );
}


/// The restrictions of a rule area as Altium's keep-out restriction mask holds them: 1 vias, 2 tracks, 4 pours, 0x18 pads
static int ruleAreaRestrictions( const ZONE& aZone )
{
    int restrictions = 0;

    if( aZone.GetDoNotAllowVias() )
        restrictions |= 0x01;

    if( aZone.GetDoNotAllowTracks() )
        restrictions |= 0x02;

    if( aZone.GetDoNotAllowZoneFills() )
        restrictions |= 0x04;

    if( aZone.GetDoNotAllowPads() )
        restrictions |= 0x18;

    return restrictions;
}


/// Whether a rule area is written as the board's Keep-Out layer: everything kept out of every copper layer
static bool isKeepOutLayerArea( const ZONE& aZone )
{
    const BOARD* board = aZone.GetBoard();
    const LSET   boardCopper = board ? LSET::AllCuMask( board->GetCopperLayerCount() ) : LSET::AllCuMask();

    return ruleAreaRestrictions( aZone ) == 0x1F && ( aZone.GetLayerSet() & boardCopper ) == boardCopper;
}


void WRITER::writeRuleArea( const ZONE& aZone )
{
    const LSET copper = aZone.GetLayerSet() & LSET::AllCuMask();

    if( copper.none() )
    {
        loss( wxS( "rule area on no copper layer" ) );
        return;
    }

    // A footprint's rule area keeps its outline in the footprint's own frame, which is where a library holds it and
    // not where a board does. A ring (a keep-out drawn as an arc with a width) is held as one outline with a seam
    // that joins its two edges; Altium draws a hole in a region as an edge of its own and hit-tests the copper
    // between the edges, so the seam is taken out and the ring is written as an outline with a hole
    SHAPE_POLY_SET outline = m_isBoard ? aZone.GetBoardOutline() : *aZone.Outline();
    outline.Unfracture();

    const int restrictions = ruleAreaRestrictions( aZone );

    if( aZone.GetDoNotAllowFootprints() )
        loss( wxS( "rule area that keeps footprints out" ) );

    if( restrictions == 0 )
    {
        loss( wxS( "rule area with no restriction Altium holds" ) );
        return;
    }

    // A rule area that keeps everything out of every copper layer is what Altium's Keep-Out layer is: the layer
    // means "keep everything out", so the reader takes an empty restriction mask there for all of them. The same
    // area written as a region on each copper layer is an object of no net there, which Altium's clearance rule holds
    // against the tracks, pads and pours beside it (the copper keep-out of a part's body, a board edge keep-out),
    // though KiCad holds a rule area to no clearance at all
    if( isKeepOutLayerArea( aZone ) )
    {
        // Not flagged as a keep-out object: the keep-out tracks of a board made in Altium are plain primitives of that
        // layer, and Altium's checks hold those, but not a primitive with the keep-out flag, against the pads beside
        // them (a board edge keep-out against the shield pads of a jack: four Clearance violations in each original,
        // none in an export that wrote the flag). The reader takes the layer alone for "keep everything out"
        writeRegion( outline, ALTIUM_KEEP_OUT_LAYER, nullptr, -1 );
        return;
    }

    // A rule area that only keeps the pour out is what Altium calls a polygon cutout, a region of kind 1 that the
    // pours on its layer go around and that is no copper of its own: written as a keep-out region it is an object of
    // no net on a plane layer, which Altium's clearance rule holds against that layer's own pour
    if( restrictions == 0x04 )
    {
        for( PCB_LAYER_ID layer : copper )
            writeRegion( outline, m_plan.Altium( layer ), nullptr, -1, false, 1 );

        return;
    }

    // Every copper layer is the multi-layer, which is how the reader reads it back; any fewer is one region a layer
    if( copper == LSET::AllCuMask() )
    {
        writeRegion( outline, ALTIUM_MULTI_LAYER, nullptr, restrictions );
        return;
    }

    for( PCB_LAYER_ID layer : copper )
        writeRegion( outline, m_plan.Altium( layer ), nullptr, restrictions );
}


void WRITER::writePad( const PAD& aPad )
{
    const PADSTACK&  stack = aPad.Padstack();
    const PAD_ATTRIB attribute = aPad.GetAttribute();
    const bool       hasHole = aPad.HasHole();
    const int        padIndex = m_padIndex++;

    if( isCopperExtension( aPad ) )
    {
        writeCopperExtension( aPad );
        return;
    }

    const double direction = EDA_ANGLE( orientationOf( aPad ) ).Normalize().AsDegrees();

    int layer;

    if( hasHole || attribute == PAD_ATTRIB::PTH || attribute == PAD_ATTRIB::NPTH )
        layer = ALTIUM_MULTI_LAYER;
    else if( aPad.IsOnLayer( F_Cu ) && aPad.IsOnLayer( B_Cu ) )
        layer = ALTIUM_MULTI_LAYER; // a pad with no hole on every copper layer is a multi-layer pad of no hole
    else if( aPad.IsOnLayer( F_Cu ) )
        layer = ALTIUM_TOP;
    else if( aPad.IsOnLayer( B_Cu ) )
        layer = ALTIUM_BOTTOM;
    else
    {
        loss( wxS( "pad on no copper layer" ) );
        return;
    }

    const PCB_LAYER_ID referenceLayer = layer == ALTIUM_BOTTOM ? B_Cu : F_Cu;

    int mode = PAD_MODE_SIMPLE;

    if( stack.Mode() == PADSTACK::MODE::FRONT_INNER_BACK )
        mode = PAD_MODE_TOP_MIDDLE_BOTTOM;
    else if( stack.Mode() == PADSTACK::MODE::CUSTOM )
        mode = PAD_MODE_FULL_STACK;

    // The layer a slot of Altium's padstack stands for
    auto layerOfSlot = [&]( int aSlot ) -> PCB_LAYER_ID
    {
        if( aSlot == 0 )
            return F_Cu;

        if( aSlot == 31 )
            return B_Cu;

        return static_cast<PCB_LAYER_ID>( B_Cu + 2 * aSlot );
    };

    std::array<PAD_LAYER, 32> slots;
    bool                      isOutlinePad = false;

    for( int slot = 0; slot < 32; slot++ )
    {
        PCB_LAYER_ID source;

        if( mode == PAD_MODE_FULL_STACK )
            source = layerOfSlot( slot );
        else if( slot == 0 )
            source = F_Cu;
        else if( slot == 31 )
            source = B_Cu;
        else
            source = In1_Cu;

        bool isOutline = false;
        slots[slot] = padLayer( aPad, source, isOutline );

        // Only the layers the pad is drawn on count when deciding it is an outline
        if( isOutline && ( slot == 0 || slot == 31 ) )
            isOutlinePad = true;
        else if( isOutline )
            slots[slot].shape = slots[slot].alternateShape = PAD_SHAPE_RECT;
    }

    // A custom shape, a trapezoid or an odd chamfer is a numbered pad with a small anchor and a region that holds
    // the outline, which is how Altium holds a pad of any other shape
    SHAPE_POLY_SET                          outline;
    std::vector<std::unique_ptr<PCB_SHAPE>> strokes;
    VECTOR2I                                anchorSize = slots[layer == ALTIUM_BOTTOM ? 31 : 0].size;

    for( int slot : { 0, 31 } )
    {
        PCB_LAYER_ID outlineLayer = layerOfSlot( slot );

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM )
            isOutlinePad = true;
    }

    if( isOutlinePad )
    {
        const int          maxError = 1000;
        const PCB_LAYER_ID outlineLayer = referenceLayer;

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM )
        {
            // The primitives, turned and moved as the pad is
            for( const std::shared_ptr<PCB_SHAPE>& primitive : aPad.GetPrimitives( outlineLayer ) )
            {
                // A line is copper of its own on the pad, which the reader folds back into the pad it touches
                if( !primitive->IsAnyFill() && primitive->GetShape() != SHAPE_T::POLY )
                {
                    PCB_SHAPE* stroke = static_cast<PCB_SHAPE*>( primitive->Clone() );
                    stroke->Rotate( VECTOR2I( 0, 0 ), orientationOf( aPad ) );
                    stroke->Move( positionOf( aPad ) + aPad.GetOffset( outlineLayer ) );
                    stroke->SetLayer( outlineLayer );
                    strokes.emplace_back( stroke );
                    continue;
                }

                SHAPE_POLY_SET shapePolygon;
                primitive->TransformShapeToPolygon( shapePolygon, UNDEFINED_LAYER, 0, maxError, ERROR_INSIDE );
                shapePolygon.Rotate( orientationOf( aPad ) );
                shapePolygon.Move( positionOf( aPad ) + aPad.GetOffset( outlineLayer ) );
                outline.BooleanAdd( shapePolygon );
            }

            // the anchor stands in the place the pad is
            PAD_LAYER anchor;
            anchor.size = aPad.GetSize( outlineLayer );
            anchor.shape =
                    aPad.GetAnchorPadShape( outlineLayer ) == PAD_SHAPE::RECTANGLE ? PAD_SHAPE_RECT : PAD_SHAPE_CIRCLE;
            anchor.alternateShape = anchor.shape;
            anchor.cornerRadius = anchor.shape == PAD_SHAPE_CIRCLE ? 100 : 0;

            for( PAD_LAYER& slotLayer : slots )
            {
                slotLayer = anchor;
                slotLayer.offset = VECTOR2I( 0, 0 );
            }
        }
        else
        {
            aPad.TransformShapeToPolygon( outline, outlineLayer, 0, maxError, ERROR_INSIDE );

            int small = std::max( 1, std::min( anchorSize.x, anchorSize.y ) / 10 );

            for( PAD_LAYER& slotLayer : slots )
            {
                slotLayer.size = VECTOR2I( small, small );
                slotLayer.shape = slotLayer.alternateShape = PAD_SHAPE_CIRCLE;
                slotLayer.cornerRadius = 100;
                slotLayer.offset = VECTOR2I( 0, 0 );
            }

            loss( wxS( "pad outline written as a region" ) );
        }

        outline.Simplify();

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM && ( layer == ALTIUM_MULTI_LAYER ) )
            loss( wxS( "through-hole custom pad outline written on one outer layer" ) );

        mode = PAD_MODE_SIMPLE;
    }

    // The hole
    int    hole = 0;
    int    holeShape = 0; // round
    int    slotLength = 0;
    double slotRotation = 0.0;

    if( hasHole )
    {
        VECTOR2I drill = aPad.GetDrillSize();

        switch( aPad.GetDrillShape() )
        {
        case PAD_DRILL_SHAPE::OBLONG:
            if( drill.x == drill.y )
            {
                hole = drill.x;
            }
            else
            {
                holeShape = 2;
                hole = std::min( drill.x, drill.y );
                slotLength = std::max( drill.x, drill.y );
                slotRotation = drill.x >= drill.y ? 0.0 : 90.0;
            }

            break;

        case PAD_DRILL_SHAPE::RECTANGLE:
            holeShape = 1;
            hole = std::max( drill.x, drill.y );

            if( drill.x != drill.y )
                loss( wxS( "rectangular hole written square" ) );

            break;

        default: hole = drill.x; break;
        }
    }

    uint16_t flags = FLAGS_SAVED_UNLOCKED;

    if( !aPad.IsOnLayer( F_Mask ) )
        flags |= FLAG_TENT_TOP;

    if( !aPad.IsOnLayer( B_Mask ) && layer != ALTIUM_TOP )
        flags |= FLAG_TENT_BOTTOM;

    // Subrecords one to four
    BYTES record;
    record.U8( RECORD_PAD );
    record.Raw( stringBlock( aPad.GetNumber() ) );
    record.Raw( stringBlock( wxEmptyString ) );
    record.Raw( stringBlock( wxS( "|&|0" ) ) );
    record.Block( std::vector<uint8_t>( 1, 0 ) );

    // Subrecord five
    std::vector<uint8_t> five( PAD_FIFTH_SUBRECORD_LENGTH, 0 );
    {
        BYTES head;
        header( head, layer, flags );
        writePoint( head, positionOf( aPad ) );

        VECTOR2I topSize = slots[0].size;
        VECTOR2I middleSize = slots[1].size;
        VECTOR2I bottomSize = slots[31].size;

        head.I32( toAltium( topSize.x ) ).I32( toAltium( topSize.y ) );
        head.I32( toAltium( middleSize.x ) ).I32( toAltium( middleSize.y ) );
        head.I32( toAltium( bottomSize.x ) ).I32( toAltium( bottomSize.y ) );
        head.I32( toAltium( hole ) );
        head.U8( slots[0].shape ).U8( slots[1].shape ).U8( slots[31].shape );
        head.F64( direction );
        head.U8( attribute == PAD_ATTRIB::NPTH ? 0 : 1 );

        std::copy( head.Data().begin(), head.Data().end(), five.begin() );
        std::copy( std::begin( PAD_TAIL_TEMPLATE ), std::end( PAD_TAIL_TEMPLATE ), five.begin() + PAD_TAIL_START );
    }

    five[62] = static_cast<uint8_t>( mode );

    if( aPad.GetLocalSolderPasteMargin().has_value() )
    {
        putI32( five, 86, toAltium( *aPad.GetLocalSolderPasteMargin() ) );
        five[101] = MODE_MANUAL;
    }
    else
    {
        five[101] = MODE_RULE;
    }

    if( aPad.GetLocalSolderMaskMargin().has_value() )
    {
        putI32( five, 90, toAltium( *aPad.GetLocalSolderMaskMargin() ) );
        five[102] = MODE_MANUAL;
    }
    else
    {
        five[102] = MODE_RULE;
    }

    putF64( five, 106, holeShape == 2 ? slotRotation : 0.0 );
    putI32( five, 114, static_cast<int32_t>( v7LayerId( layer ) ) );

    std::string seed = m_footprintName + "/" + std::to_string( padIndex );
    fillIdentity( five.data() + 126, 32, seed );

    putI32( five, 158, toAltium( aPad.GetPadToDieLength() ) );

    if( aPad.GetPadToDieDelay() != 0 )
        putF64( five, 194, static_cast<double>( aPad.GetPadToDieDelay() ) / 1e18 );

    record.Block( five );

    // Subrecord six, the sizes and shapes of every layer and the shape of the hole
    BYTES six;

    for( int i = 0; i < 29; i++ )
    {
        VECTOR2I size = mode == PAD_MODE_FULL_STACK ? slots[i + 2].size : slots[1].size;
        six.I32( toAltium( size.x ) );
    }

    for( int i = 0; i < 29; i++ )
    {
        VECTOR2I size = mode == PAD_MODE_FULL_STACK ? slots[i + 2].size : slots[1].size;
        six.I32( toAltium( size.y ) );
    }

    for( int i = 0; i < 29; i++ )
        six.U8( mode == PAD_MODE_FULL_STACK ? slots[i + 2].shape : slots[1].shape );

    six.U8( 0 );
    six.U8( holeShape );
    six.I32( toAltium( slotLength ) );
    six.F64( holeShape == 2 || holeShape == 1 ? slotRotation : 0.0 );

    for( int slot = 0; slot < 32; slot++ )
        six.I32( hasHole ? toAltium( slots[slot].offset.x ) : 0 );

    for( int slot = 0; slot < 32; slot++ )
        six.I32( hasHole ? -toAltium( slots[slot].offset.y ) : 0 );

    bool hasRoundRect = false;

    for( const PAD_LAYER& slotLayer : slots )
        hasRoundRect |= slotLayer.alternateShape == PAD_SHAPE_ROUND_RECT;

    six.U8( hasRoundRect ? 1 : 0 );

    for( int slot = 0; slot < 32; slot++ )
        six.U8( mode == PAD_MODE_FULL_STACK || slot == 0 || slot == 31 ? slots[slot].alternateShape
                                                                       : slots[1].alternateShape );

    for( int slot = 0; slot < 32; slot++ )
        six.U8( mode == PAD_MODE_FULL_STACK || slot == 0 || slot == 31 ? slots[slot].cornerRadius
                                                                       : slots[1].cornerRadius );

    record.Block( six.Data() );

    emitRecord( RECORD_PAD, record.Data() );

    if( isOutlinePad )
    {
        writeRegion( outline, layer == ALTIUM_BOTTOM ? ALTIUM_BOTTOM : ALTIUM_TOP, &aPad );

        for( const std::unique_ptr<PCB_SHAPE>& stroke : strokes )
            writeShape( *stroke );
    }
}


void WRITER::writeShape( const PCB_SHAPE& aShape )
{
    // A graphic on copper that KiCad holds on a net is copper of that net: the Fill or Region it becomes carries the net,
    // or Altium takes it for copper of no net and shorts it against every pad and via it covers
    struct NET_RESTORE
    {
        uint16_t& m_target;
        uint16_t  m_saved;
        ~NET_RESTORE() { m_target = m_saved; }
    } netRestore{ m_net, m_net };

    if( aShape.IsOnCopperLayer() && aShape.GetNetCode() > 0 )
        m_net = NetOf( aShape.GetNetCode() );

    int layer = m_plan.Altium( aShape.GetLayer() );

    if( layer == 0 )
    {
        loss( wxS( "graphic on a layer with no Altium counterpart" ) );
        return;
    }

    const int width = aShape.GetWidth();
    const int maxError = 1000;

    if( aShape.GetStroke().GetLineStyle() != LINE_STYLE::SOLID
        && aShape.GetStroke().GetLineStyle() != LINE_STYLE::DEFAULT )
        loss( wxS( "dashed line written solid" ) );

    switch( aShape.GetShape() )
    {
    case SHAPE_T::SEGMENT: writeTrack( aShape.GetStart(), aShape.GetEnd(), width, layer ); return;

    case SHAPE_T::ARC:
        writeArcShape( SHAPE_ARC( aShape.GetStart(), aShape.GetArcMid(), aShape.GetEnd(), 0 ), width, layer );
        return;

    case SHAPE_T::CIRCLE:
        if( !aShape.IsAnyFill() )
        {
            writeArc( aShape.GetCenter(), aShape.GetRadius(), 0.0, 360.0, width, layer );
            return;
        }

        break;

    case SHAPE_T::RECTANGLE:
        if( aShape.IsAnyFill() )
        {
            std::vector<VECTOR2I> corners = aShape.GetRectCorners();

            if( aShape.GetCornerRadius() == 0 && width == 0 && corners.size() == 4
                && ( ( corners[0].x == corners[1].x && corners[1].y == corners[2].y )
                     || ( corners[0].y == corners[1].y && corners[1].x == corners[2].x ) ) )
            {
                writeFill( corners[0], corners[2], layer );
                return;
            }
        }

        break;

    case SHAPE_T::POLY:
    case SHAPE_T::BEZIER: break;

    default: loss( wxS( "graphic shape Altium cannot hold" ) ); return;
    }

    if( aShape.IsAnyFill() )
    {
        SHAPE_POLY_SET polygons;
        aShape.TransformShapeToPolygon( polygons, aShape.GetLayer(), 0, maxError, ERROR_INSIDE );

        if( width > 0 && aShape.GetShape() != SHAPE_T::POLY )
            loss( wxS( "outline of a filled graphic merged into its fill" ), 0 );

        polygons.Simplify();
        writeRegion( polygons, layer );
        return;
    }

    // an outline: its edges as tracks and arcs
    for( SHAPE* effective : aShape.MakeEffectiveShapes( true ) )
    {
        if( effective->Type() == SH_SEGMENT )
        {
            SEG segment = static_cast<SHAPE_SEGMENT*>( effective )->GetSeg();
            writeTrack( segment.A, segment.B, width, layer );
        }
        else if( effective->Type() == SH_ARC )
        {
            writeArcShape( *static_cast<SHAPE_ARC*>( effective ), width, layer );
        }
        else if( effective->Type() == SH_LINE_CHAIN )
        {
            const SHAPE_LINE_CHAIN* chain = static_cast<SHAPE_LINE_CHAIN*>( effective );

            for( int i = 0; i < chain->SegmentCount(); i++ )
                writeTrack( chain->CSegment( i ).A, chain->CSegment( i ).B, width, layer );
        }
        else
        {
            loss( wxS( "graphic shape Altium cannot hold" ) );
        }

        delete effective;
    }
}


void WRITER::writeText( const BOARD_ITEM& aItem, const EDA_TEXT& aText, int aLayer, bool aIsDesignator,
                        bool aIsComment )
{
    wxString text = aText.GetText();

    // A library's designator and comment are the special strings; a board's hold the designator and comment themselves
    if( aIsDesignator && !m_isBoard )
        text = wxS( ".Designator" );
    else if( aIsComment && !m_isBoard )
        text = wxS( ".Comment" );
    else if( aIsDesignator || aIsComment )
        text = aText.GetText();
    else if( text == wxS( "${VALUE}" ) )
        text = wxS( ".Comment" );
    else if( text == wxS( "${REFERENCE}" ) )
        text = wxS( ".Designator" );
    else if( text == wxS( "${LAYER}" ) )
        text = wxS( ".Layer_Name" );

    const bool      isMirrored = aText.IsMirrored();
    const VECTOR2I  size = aText.GetTextSize();
    const int       height = std::max( size.y, 1 );
    const EDA_ANGLE angle = aText.GetTextAngle();
    const bool      isMultiline = aText.GetText().Contains( wxS( "\n" ) );

    // A library's designator and comment are written to read the right way up in the footprint's own frame. On a board
    // they were turned to read well where the footprint stands, which in the frame of the footprint can be upside
    // down, and Altium draws such a text upside down, which reads as backwards. Altium places a string by the lower
    // left corner of its box, at the string's rotation: turned half a turn, the string takes the opposite corner of
    // the box for its anchor, and so covers the area it covered.
    const double angleDegrees = EDA_ANGLE( angle ).Normalize().AsDegrees();
    const bool   isTurned = !m_isBoard && ( aIsDesignator || aIsComment ) && !isMirrored && !isMultiline
                            && angleDegrees > 90.0 + 1e-6 && angleDegrees <= 270.0 + 1e-6;


    // KiCad draws the text on its own measure of the glyphs, which the reader copies; so the record is set to
    // land the reader's text where this text is
    std::unique_ptr<BOARD_ITEM> measuring( static_cast<BOARD_ITEM*>( aItem.Clone() ) );
    EDA_TEXT*                   measure = dynamic_cast<EDA_TEXT*>( measuring.get() );

    if( !measure )
        return;

    const int strokeWidth = aText.GetTextThickness() > 0 ? aText.GetTextThickness() : aText.GetEffectiveTextPenWidth();

    measure->SetFont( nullptr );
    measure->SetTextThickness( strokeWidth );
    measure->SetBold( false );
    measure->SetBoldFlag( false );

    VECTOR2I position;
    double   rectWidth = 0;

    TEXT_ATTRIBUTES original = measure->GetAttributes();
    int justification = 8 + 1; // left bottom, Altium's 9 positions run from 1 (left top) to 9 (right bottom)

    // The reader falls back to justifying the text in a box when its glyph run has no width inside its pen
    bool isRun = !isMultiline;

    if( isRun )
    {
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        measure->SetMirrored( false );
        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        measure->SetTextSize( VECTOR2I( height, height ) );

        if( measure->GetEffectiveTextShape()->BBox().GetWidth() - measure->GetEffectiveTextPenWidth() <= 0 )
            isRun = false;

        measure->SetAttributes( original );
    }

    if( isRun )
    {
        // The reader measures a square left-bottom run and scales it
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        measure->SetMirrored( isMirrored );

        // where this text's ink sits with the anchor at the origin
        measure->SetTextSize( size );
        BOX2I originalInk = measure->GetEffectiveTextShape()->BBox();

        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        BOX2I leftBottomInk = measure->GetEffectiveTextShape()->BBox();

        VECTOR2I shift = originalInk.GetOrigin() - leftBottomInk.GetOrigin();

        VECTOR2I anchor = aText.GetTextPos() + [&]()
        {
            VECTOR2I rotated = shift;
            RotatePoint( rotated, angle );
            return rotated;
        }();

        // the reader's square run
        measure->SetMirrored( false );
        measure->SetTextSize( VECTOR2I( height, height ) );
        BOX2I  run = measure->GetEffectiveTextShape()->BBox();
        double pen = measure->GetEffectiveTextPenWidth();
        double centreWidth = run.GetWidth() - pen;

        double scale = std::clamp( static_cast<double>( size.x ) / height, 0.5, 1.35 );

        if( std::abs( scale - static_cast<double>( size.x ) / height ) > 1e-9 )
            loss( wxS( "text width factor outside Altium's range" ) );

        if( centreWidth <= 0 )
            scale = 1.0;

        rectWidth = scale * centreWidth + 2.0 * strokeWidth;

        double sign = isMirrored ? -1.0 : 1.0;
        double alongRun = -( run.GetLeft() + pen / 2.0 ) * scale;
        double down = 0.1302 * height;

        VECTOR2I offset( KiROUND( sign * alongRun ), KiROUND( down ) );
        RotatePoint( offset, angle );
        position = anchor - offset;

        if( isTurned )
        {
            // from the lower left corner of the box to the upper right one, in the frame of the string; y is down
            VECTOR2I opposite( KiROUND( rectWidth ), -height );
            RotatePoint( opposite, angle );
            position += opposite;
        }

        measure->SetAttributes( original );
    }
    else
    {
        // The reader justifies a text of several lines inside the box of its square run
        measure->SetTextSize( VECTOR2I( height, height ) );
        measure->SetTextAngle( ANGLE_0 );
        measure->SetMirrored( isMirrored );

        int measured = measure->GetTextBox( nullptr ).GetWidth() - 3 * measure->GetEffectiveTextPenWidth();

        if( isMirrored )
            measured = -measured;

        VECTOR2I          offset( 0, 0 );
        GR_TEXT_H_ALIGN_T horizontal = aText.GetHorizJustify();
        GR_TEXT_V_ALIGN_T vertical = aText.GetVertJustify();

        if( horizontal == GR_TEXT_H_ALIGN_CENTER )
            offset.x += measured / 2;
        else if( horizontal == GR_TEXT_H_ALIGN_RIGHT )
            offset.x += measured;

        if( vertical == GR_TEXT_V_ALIGN_TOP )
            offset.y -= height;
        else if( vertical == GR_TEXT_V_ALIGN_CENTER )
            offset.y -= height / 2;

        if( vertical == GR_TEXT_V_ALIGN_TOP )
            offset.y -= static_cast<int>( height * 0.0407 );
        else if( vertical == GR_TEXT_V_ALIGN_CENTER )
            offset.y += static_cast<int>( height * 0.0355 );
        else
            offset.y += static_cast<int>( height * 0.1225 );

        RotatePoint( offset, angle );
        position = aText.GetTextPos() - offset;

        int row = vertical == GR_TEXT_V_ALIGN_TOP ? 0 : vertical == GR_TEXT_V_ALIGN_CENTER ? 1 : 2;
        int column = horizontal == GR_TEXT_H_ALIGN_LEFT ? 0 : horizontal == GR_TEXT_H_ALIGN_CENTER ? 1 : 2;
        justification = column * 3 + row + 1;

        if( size.x != size.y )
            loss( wxS( "text of several lines drawn with equal width and height" ) );
    }

    // The record
    std::vector<uint8_t> record( std::begin( TEXT_TEMPLATE ), std::end( TEXT_TEMPLATE ) );

    {
        BYTES head;
        header( head, aLayer, FLAGS_SAVED_UNLOCKED );
        std::copy( head.Data().begin(), head.Data().end(), record.begin() );
    }

    VECTOR2I altium = altiumPoint( position );
    putI32( record, 13, altium.x );
    putI32( record, 17, altium.y );
    putI32( record, 21, toAltium( height ) );
    putU16( record, 25, 1 );
    putF64( record, 27, EDA_ANGLE( isTurned && isRun ? angle + ANGLE_180 : angle ).Normalize().AsDegrees() );
    record[35] = isMirrored ? 1 : 0;
    putI32( record, 36, toAltium( strokeWidth ) );
    record[40] = aIsComment ? 1 : 0;
    record[41] = aIsDesignator ? 1 : 0;
    record[43] = 0;
    record[44] = aText.IsBold() ? 1 : 0;
    record[45] = aText.IsItalic() ? 1 : 0;
    putI32( record, 115, static_cast<int32_t>( m_wideStrings.size() ) );
    putI32( record, 124, toAltium( static_cast<int>( std::lround( rectWidth ) ) ) );
    putI32( record, 128, toAltium( height ) );
    record[132] = static_cast<uint8_t>( justification );
    record[160] = 0;
    putI32( record, 226, static_cast<int32_t>( v7LayerId( aLayer ) ) );
    record[230] = 0;
    record[231] = 0;
    record[240] = isRun ? 0 : 1;

    m_wideStrings.push_back( text );

    BYTES textRecord;
    textRecord.U8( RECORD_TEXT ).Block( record );
    textRecord.Raw( stringBlock( text ) );
    emitRecord( RECORD_TEXT, textRecord.Data() );
}


std::vector<uint8_t> WRITER::FootprintData( const FOOTPRINT& aFootprint, int& aPrimitiveCount,
                                            std::vector<wxString>& aWideStrings, std::vector<int>& aPadRecordIndices )
{
    m_libraryStream = RECORD_STREAM();
    m_wideStrings.clear();
    m_padRecordIndices.clear();
    m_libraryStream.bytes.Raw( stringBlock( aFootprint.GetFPID().GetLibItemName().wx_str() ) );

    writeFootprintContent( aFootprint );

    aPrimitiveCount = m_libraryStream.count;
    aWideStrings = m_wideStrings;
    aPadRecordIndices = m_padRecordIndices;
    return m_libraryStream.bytes.Data();
}


void WRITER::BoardFootprint( const FOOTPRINT& aFootprint, uint16_t aComponent )
{
    m_component = aComponent;
    writeFootprintContent( aFootprint );
    m_component = 0xFFFF;
    m_net = 0xFFFF;
    m_footprint = nullptr;
}


void WRITER::writeFootprintContent( const FOOTPRINT& aFootprint )
{
    m_padIndex = 0;
    m_footprint = &aFootprint;
    m_footprintName = aFootprint.GetFPID().GetLibItemName().wx_str().ToStdString();

    if( m_isBoard )
        m_footprintName += "/" + aFootprint.GetReference().ToStdString();

    for( const PAD* pad : aFootprint.Pads() )
    {
        m_net = NetOf( pad->GetNetCode() );

        if( !m_isBoard )
            m_padRecordIndices.push_back( m_libraryStream.count );

        writePad( *pad );
    }

    m_net = 0xFFFF;

    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() == PCB_SHAPE_T )
        {
            writeShape( *static_cast<const PCB_SHAPE*>( item ) );
        }
        else if( item->Type() == PCB_TEXT_T )
        {
            const PCB_TEXT* text = static_cast<const PCB_TEXT*>( item );
            int             layer = m_plan.Altium( text->GetLayer() );

            if( !text->IsVisible() )
                loss( wxS( "hidden text" ) );
            else if( layer == 0 || text->GetText().IsEmpty() )
                loss( wxS( "text on a layer with no Altium counterpart" ) );
            else
                writeText( *text, *text, layer, false, false );
        }
        else
        {
            loss( wxS( "graphic item Altium cannot hold" ) );
        }
    }

    for( const PCB_FIELD* field : { &aFootprint.Reference(), &aFootprint.Value() } )
    {
        int layer = m_plan.Altium( field->GetLayer() );

        // A board keeps a hidden designator or comment, and says in the component that it is hidden
        if( ( !field->IsVisible() && !m_isBoard ) || layer == 0 || field->GetText().IsEmpty() )
        {
            loss( wxS( "hidden reference or value" ) );
            continue;
        }

        writeText( *field, *field, layer, field == &aFootprint.Reference(), field == &aFootprint.Value() );
    }

    for( const ZONE* zone : aFootprint.Zones() )
    {
        if( zone->GetIsRuleArea() )
            writeRuleArea( *zone );
        else
            loss( wxS( "copper or other zone" ) );
    }
}


void collectLayers( const FOOTPRINT& aFootprint, std::set<PCB_LAYER_ID>& aLayers )
{
    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
        aLayers.insert( item->GetLayer() );

    aLayers.insert( aFootprint.Reference().GetLayer() );
    aLayers.insert( aFootprint.Value().GetLayer() );
}

} // namespace


// ---------------------------------------------------------------------------------------------------------------
// The board: .PcbDoc
//
// The streams and the board, net and component records are written from what PCB_IO_ALTIUM_DESIGNER reads and from
// the public test boards of this repository; AltiumSharp was not consulted for them. The primitives are those of the
// library writer above.
// ---------------------------------------------------------------------------------------------------------------

namespace
{

/// A coordinate in the text of a property: mils, to the tenth of a micro-inch Altium keeps
std::string milText( int aNanometers )
{
    int64_t units = toAltium( aNanometers );
    bool    isNegative = units < 0;
    units = std::abs( units );

    return fmt::format( "{}{}.{:04d}mil", isNegative ? "-" : "", units / 10000, units % 10000 );
}


std::string degreesText( double aDegrees )
{
    return fmt::format( "{:.9f}", aDegrees );
}


/// A number as Altium writes a float field of a record: a sign or a space, 14 digits and a four digit exponent, as in
/// " 9.00000000000000E+0001"
std::string delphiExponent( double aValue )
{
    std::string  text = fmt::format( "{:.14E}", std::abs( aValue ) ); // 9.00000000000000E+01
    const size_t exponentAt = text.find( 'E' );
    const char   exponentSign = text[exponentAt + 1];
    std::string  digits = text.substr( exponentAt + 2 );

    while( digits.size() < 4 )
        digits.insert( digits.begin(), '0' );

    return std::string( aValue < 0 ? "-" : " " ) + text.substr( 0, exponentAt ) + "E" + exponentSign + digits;
}


/// A text property, in the encodings the reader looks for: Latin-1 as it is, anything else as UTF-8
std::string textProperty( const std::string& aKey, const wxString& aValue )
{
    wxString clean = aValue;
    clean.Replace( wxS( "|" ), wxS( "_" ) );
    clean.Replace( wxS( "\n" ), wxS( " " ) );
    clean.Replace( wxS( "\r" ), wxS( " " ) );

    if( isLatin1( clean ) )
        return "|" + aKey + "=" + latin1( clean );

    return "|%UTF8%" + aKey + "=" + std::string( clean.utf8_str() );
}


/// A property the reader reads as a Unicode string: the Latin-1 text, and the character codes if it needs more
std::string unicodeProperty( const std::string& aKey, const wxString& aValue, bool& aHasUnicode )
{
    std::string text = "|" + aKey + "=" + latin1( aValue );

    if( !isLatin1( aValue ) )
    {
        std::string codes;

        for( wxUniChar character : aValue )
            codes += ( codes.empty() ? "" : "," ) + std::to_string( character.GetValue() );

        text += "|UNICODE__" + aKey + "=" + codes;
        aHasUnicode = true;
    }

    return text;
}


/// One vertex of an outline, in KiCad's coordinates
struct OUTLINE_VERTEX
{
    bool     isRound = false;
    VECTOR2I position;
    VECTOR2I center;
    int      radius = 0;
    double   startAngle = 0.0;
    double   endAngle = 0.0;
};


/// The vertices of an outline as Altium holds them: a point, or an arc from where it starts as the outline goes
std::vector<OUTLINE_VERTEX> outlineVertices( const SHAPE_LINE_CHAIN& aChain )
{
    std::vector<OUTLINE_VERTEX> vertices;

    // Altium measures angles counter-clockwise on a page whose y axis points up
    auto angleOf = []( const VECTOR2I& aPoint, const VECTOR2I& aCenter )
    {
        double degrees = RAD2DEG( std::atan2( -static_cast<double>( aPoint.y - aCenter.y ),
                                              static_cast<double>( aPoint.x - aCenter.x ) ) );
        return degrees < 0 ? degrees + 360.0 : degrees;
    };

    auto isBetween = []( double aFrom, double aTo, double aAngle )
    {
        double span = std::fmod( aTo - aFrom + 720.0, 360.0 );
        double reach = std::fmod( aAngle - aFrom + 720.0, 360.0 );
        return reach <= span;
    };

    for( int i = 0; i < aChain.PointCount() && i != -1; i = aChain.NextShape( i ) )
    {
        OUTLINE_VERTEX vertex;

        if( aChain.IsArcStart( i ) )
        {
            const SHAPE_ARC& arc = aChain.Arc( aChain.ArcIndex( i ) );

            vertex.isRound = true;
            vertex.position = arc.GetP0();
            vertex.center = arc.GetCenter();
            vertex.radius = arc.GetRadius();

            double fromAngle = angleOf( arc.GetP0(), vertex.center );
            double toAngle = angleOf( arc.GetP1(), vertex.center );
            double midAngle = angleOf( arc.GetArcMid(), vertex.center );

            // A whole circle is two half circles: an arc from an angle to itself is none, to Altium
            if( ( arc.GetP0() - arc.GetP1() ).EuclideanNorm() < 10 )
            {
                vertex.startAngle = fromAngle;
                vertex.endAngle = std::fmod( fromAngle + 180.0, 360.0 );
                vertices.push_back( vertex );

                OUTLINE_VERTEX other = vertex;
                other.position = vertex.center * 2 - vertex.position;
                other.startAngle = vertex.endAngle;
                other.endAngle = vertex.startAngle;
                vertices.push_back( other );

                continue;
            }

            // The vertex is where the outline reaches the arc, and the arc runs counter-clockwise from its start
            // angle to its end angle
            if( isBetween( fromAngle, toAngle, midAngle ) )
            {
                vertex.startAngle = fromAngle;
                vertex.endAngle = toAngle;
            }
            else
            {
                vertex.startAngle = toAngle;
                vertex.endAngle = fromAngle;
            }
        }
        else
        {
            // The point after an arc is kept even where it is only the end of the arc: Altium draws an arc from its
            // vertex to the vertex after it, so an outline without that vertex draws the arc to wherever the next
            // line ends
            vertex.position = aChain.CPoint( i );
        }

        vertices.push_back( vertex );
    }

    return vertices;
}


/// The vertices of a region's outline in the shape-based layout, which carries arcs
void appendRegionOutline( BYTES& aBody, const std::vector<OUTLINE_VERTEX>& aVertices )
{
    aBody.U32( static_cast<uint32_t>( aVertices.size() ) );

    // One more than the count: the closing vertex repeats the first, as a point
    for( size_t i = 0; i <= aVertices.size(); i++ )
    {
        const OUTLINE_VERTEX& vertex = aVertices[i % aVertices.size()];
        const bool            isClosing = i == aVertices.size();
        const bool            isRound = vertex.isRound && !isClosing;
        VECTOR2I              position = altiumPoint( vertex.position );
        VECTOR2I              center = altiumPoint( vertex.center );

        aBody.U8( isRound ? 1 : 0 ).I32( position.x ).I32( position.y );
        aBody.I32( isRound ? center.x : 0 ).I32( isRound ? center.y : 0 );
        aBody.I32( isRound ? toAltium( vertex.radius ) : 0 );
        aBody.F64( isRound ? vertex.startAngle : 0.0 ).F64( isRound ? vertex.endAngle : 0.0 );
    }
}


/// A region of a board: an outline with arcs, as the shape-based stream holds it
void writeOutlineRegion( WRITER& aWriter, BYTES& aStream, int& aCount, const std::vector<OUTLINE_VERTEX>& aVertices,
                         int aLayer, bool aIsBoardCutout )
{
    BYTES body;
    commonHeader( body, aLayer, FLAGS_SAVED_UNLOCKED );
    body.U8( 0 );
    body.U16( 0 );
    body.U8( 0 ).U8( 0 );

    std::string properties = "V7_LAYER=" + altiumLayerName( aLayer )
                             + "|NAME= |KIND=0|SUBPOLYINDEX=65535|UNIONINDEX=0|ARCRESOLUTION=0.5mil"
                               "|ISSHAPEBASED=TRUE|CAVITYHEIGHT=0mil";

    if( aIsBoardCutout )
        properties += "|ISBOARDCUTOUT=TRUE";

    body.Raw( propertyBlock( properties ) );
    appendRegionOutline( body, aVertices );

    aStream.U8( RECORD_REGION ).Block( body.Data() );
    aCount++;
    (void) aWriter;
}


/// What the stackup of a board says about the layers of the layer table, by Altium layer number
std::map<int, STACK_LAYER> stackLayers( BOARD& aBoard, const LAYER_PLAN& aPlan, int aCopperCount,
                                        const std::vector<int>& aCopperNumbers )
{
    std::map<int, STACK_LAYER> layers;

    // Names: copper by its place in the stack, the others by their own layers
    std::vector<PCB_LAYER_ID> copper;

    for( int i = 0; i < aCopperCount; i++ )
    {
        if( i == 0 )
            copper.push_back( F_Cu );
        else if( i == aCopperCount - 1 )
            copper.push_back( B_Cu );
        else
            copper.push_back( static_cast<PCB_LAYER_ID>( B_Cu + 2 * i ) );
    }

    for( size_t i = 0; i < copper.size() && i < aCopperNumbers.size(); i++ )
        layers[aCopperNumbers[i]].name = std::string( aBoard.GetLayerName( copper[i] ).utf8_str() );

    for( PCB_LAYER_ID layer : { F_SilkS, B_SilkS, F_Paste, B_Paste, F_Mask, B_Mask } )
        layers[aPlan.Altium( layer )].name = std::string( aBoard.GetLayerName( layer ).utf8_str() );

    for( const auto& [layer, slot] : aPlan.Mechanical() )
        layers[ALTIUM_FIRST_MECHANICAL + slot - 1].name = std::string( aBoard.GetLayerName( layer ).utf8_str() );

    // The copper and the dielectric under it, down the stack
    const BOARD_STACKUP& stackup = aBoard.GetDesignSettings().GetStackupDescriptor();
    size_t               copperIndex = 0;
    STACK_LAYER*         current = nullptr;
    bool                 hasDielectric = false;
    int64_t              dielectricThickness = 0;

    auto finishDielectric = [&]()
    {
        if( current && hasDielectric )
            current->dielectricHeight = milText( static_cast<int>( dielectricThickness ) );

        hasDielectric = false;
        dielectricThickness = 0;
    };

    for( const BOARD_STACKUP_ITEM* item : stackup.GetList() )
    {
        if( item->GetType() == BS_ITEM_TYPE_COPPER )
        {
            finishDielectric();

            if( copperIndex >= aCopperNumbers.size() )
                break;

            current = &layers[aCopperNumbers[copperIndex++]];
            current->copperThickness = milText( item->GetThickness() );
        }
        else if( item->GetType() == BS_ITEM_TYPE_DIELECTRIC && current )
        {
            for( int sub = 0; sub < std::max( item->GetSublayersCount(), 1 ); sub++ )
            {
                if( !hasDielectric )
                {
                    current->dielectricMaterial = std::string( item->GetMaterial( sub ).utf8_str() );
                    current->dielectricConstant = fmt::format( "{:.3f}", item->GetEpsilonR( sub ) );
                }

                hasDielectric = true;
                dielectricThickness += item->GetThickness( sub );
            }
        }
    }

    finishDielectric();
    return layers;
}


std::string guidText( const std::string& aSeed )
{
    uint8_t bytes[16];
    fillIdentity( bytes, 16, aSeed );

    std::string text = "{";

    for( int i = 0; i < 16; i++ )
    {
        text += fmt::format( "{:02X}", bytes[i] );

        if( i == 3 || i == 5 || i == 7 || i == 9 )
            text += "-";
    }

    return text + "}";
}


/// What Altium keeps a model in: the STEP text, compressed with zlib
std::vector<uint8_t> zlibCompressed( const std::vector<char>& aData )
{
    wxMemoryOutputStream sink;

    {
        wxZlibOutputStream zlibStream( sink );
        zlibStream.Write( aData.data(), aData.size() );
    }

    std::vector<uint8_t> result( sink.GetLength() );
    sink.CopyTo( result.data(), result.size() );
    return result;
}

/// The properties that give a polygon or the board its outline: a vertex at a time, a point or an arc
std::string vertexProperties( const std::vector<OUTLINE_VERTEX>& aVertices )
{
    std::string text;

    for( size_t i = 0; i < aVertices.size(); i++ )
    {
        const OUTLINE_VERTEX& vertex = aVertices[i];
        const std::string     index = std::to_string( i );
        const VECTOR2I        center = vertex.isRound ? vertex.center : VECTOR2I( 0, 0 );

        text += "|KIND" + index + "=" + ( vertex.isRound ? "1" : "0" );
        text += "|VX" + index + "=" + milText( shiftedX( vertex.position.x ) ) + "|VY" + index + "="
                + milText( -shiftedY( vertex.position.y ) );
        text += "|CX" + index + "=" + milText( shiftedX( center.x ) ) + "|CY" + index + "="
                + milText( -shiftedY( center.y ) );
        text += "|SA" + index + "=" + degreesText( vertex.startAngle ) + "|EA" + index + "="
                + degreesText( vertex.endAngle );
        text += "|R" + index + "=" + milText( vertex.radius );
    }

    return text;
}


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

    /// The layer pairs, the toggles and the layer sets, which follow the table of layers
    std::string Sets() const
    {
        std::string text;
        put( text, "LAYERPAIR0LOW", "TOP" );
        put( text, "LAYERPAIR0HIGH", "BOTTOM" );
        put( text, "LAYERPAIR0DRILLGUIDE", "FALSE" );
        put( text, "LAYERPAIR0DRILLDRAWING", "FALSE" );
        put( text, "LAYERPAIR0SUBSTACK_0", m_stackId );

        // One character a layer of the table: every layer on, except the mechanical layers no primitive is on
        std::string toggles;

        for( int number = 1; number <= TABLE_LAYER_COUNT; number++ )
        {
            const bool isMechanical =
                    number >= ALTIUM_FIRST_MECHANICAL && number < ALTIUM_FIRST_MECHANICAL + MECHANICAL_SLOTS;
            toggles += ( !isMechanical || isSlotEnabled( number - ALTIUM_FIRST_MECHANICAL + 1 ) ) ? '1' : '0';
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

    bool isSlotEnabled( int aSlot ) const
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
        return found != m_stack.end() && !found->second.name.empty() ? found->second.name : defaultLayerName( aNumber );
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
        layer.isUsed = isSlotEnabled( aSlot );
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


/// A clearance rule of the board's custom rules (its .kicad_dru) that names two sets of pads, as the Altium importer
/// writes one for a pad class: the same pads on both sides, with a clearance of their own
struct PAD_CLEARANCE_RULE
{
    std::string              name;
    int                      clearance = 0; ///< nanometers
    std::vector<std::string> members;       ///< "designator-pad number", as Altium names the members of a pad class

    /// For a rule of components rather than pads (a star point), the scopes it is written with and no pad class
    std::string firstScope;
    std::string secondScope;
};


std::vector<PAD_CLEARANCE_RULE> padClearanceRules( const BOARD& aBoard )
{
    std::vector<PAD_CLEARANCE_RULE> result;

    if( aBoard.GetFileName().IsEmpty() )
        return result;

    wxFileName path( aBoard.GetFileName() );
    path.SetExt( wxS( "kicad_dru" ) );

    if( !path.FileExists() )
        return result;

    std::ifstream      file( std::string( path.GetFullPath().utf8_str() ) );
    std::ostringstream text;
    text << file.rdbuf();
    const std::string rules = text.str();

    static const std::regex ruleStart( "\\(rule \"([^\"]*)\"" );
    static const std::regex clearance( "\\(constraint clearance \\(min ([0-9.]+)mm\\)\\)" );
    static const std::regex condition( "\\(condition \"([^\"]*)\"\\)" );
    static const std::regex pad( "([AB])\\.Reference == '([^']*)' && ([AB])\\.Pad_Number == '([^']*)'" );

    std::vector<std::pair<size_t, std::string>> starts;

    for( std::sregex_iterator it( rules.begin(), rules.end(), ruleStart ), end; it != end; ++it )
        starts.emplace_back( static_cast<size_t>( it->position() ), ( *it )[1].str() );

    for( size_t i = 0; i < starts.size(); i++ )
    {
        const size_t      to = i + 1 < starts.size() ? starts[i + 1].first : rules.size();
        const std::string block = rules.substr( starts[i].first, to - starts[i].first );
        std::smatch       gap, test;

        if( !std::regex_search( block, gap, clearance ) || !std::regex_search( block, test, condition ) )
            continue;

        const std::string expression = test[1].str();

        // The rule of a whole component (the star point of a grounding scheme, whose pads lie against each other on
        // purpose): "A.Reference == 'SP1' && B.Reference == 'SP1'", or the first alone for the rest of the board
        {
            static const std::regex component(
                    "^\\s*A\\.Reference == '([^']*)'\\s*(?:&&\\s*B\\.Reference == '([^']*)'\\s*)?$" );
            std::smatch found;

            if( std::regex_match( expression, found, component ) && ( !found[2].matched || found[2] == found[1] ) )
            {
                double            componentMillimeters = 0.0;
                const std::string componentValue = gap[1].str();
                const auto        componentParsed = fast_float::from_chars(
                        componentValue.data(), componentValue.data() + componentValue.size(), componentMillimeters );

                if( componentParsed.ec != std::errc() )
                    continue;

                PAD_CLEARANCE_RULE rule;
                rule.name = starts[i].second;
                rule.clearance = pcbIUScale.mmToIU( componentMillimeters );
                rule.firstScope = "InComponent('" + found[1].str() + "')";
                rule.secondScope = found[2].matched ? rule.firstScope : "All";
                result.push_back( rule );
                continue;
            }
        }

        std::set<std::string> sideA, sideB;
        std::string           rest = expression;

        for( std::sregex_iterator it( expression.begin(), expression.end(), pad ), end; it != end; ++it )
        {
            if( ( *it )[1].str() != ( *it )[3].str() )
                continue;

            ( ( *it )[1].str() == "A" ? sideA : sideB ).insert( ( *it )[2].str() + "-" + ( *it )[4].str() );
        }

        // Nothing but those terms and their glue: any other condition is not a pad class
        rest = std::regex_replace( rest, pad, "" );
        rest.erase( std::remove_if( rest.begin(), rest.end(),
                                    []( char aChar )
                                    {
                                        return aChar == '(' || aChar == ')' || aChar == '|' || aChar == '&'
                                               || aChar == ' ';
                                    } ),
                    rest.end() );

        if( !rest.empty() || sideA.empty() || sideA != sideB )
            continue;

        double            millimeters = 0.0;
        const std::string value = gap[1].str();
        const auto        parsed = fast_float::from_chars( value.data(), value.data() + value.size(), millimeters );

        if( parsed.ec != std::errc() )
            continue;

        PAD_CLEARANCE_RULE rule;
        rule.name = starts[i].second;
        rule.clearance = pcbIUScale.mmToIU( millimeters );
        rule.members.assign( sideA.begin(), sideA.end() );

        const std::string prefix = "Altium Clearance ";

        if( rule.name.compare( 0, prefix.size(), prefix ) == 0 )
            rule.name = rule.name.substr( prefix.size() );

        rule.name += " pads";
        result.push_back( rule );
    }

    return result;
}


/// A name for a record of a kind Altium names with eight letters, the same every time for the same seed
std::string uniqueIdText( const std::string& aSeed )
{
    uint8_t bytes[8];
    fillIdentity( bytes, 8, aSeed );

    std::string text;

    for( uint8_t byte : bytes )
        text += static_cast<char>( 'A' + byte % 26 );

    return text;
}


/// The rules of a board as the records of Rules6, which number their priorities a kind at a time
class RULE_RECORDS
{
public:
    /// \a aExtra holds the properties of the kind, each led by a bar
    void Add( const std::string& aKind, const std::string& aScope, const std::string& aExtra,
              const std::string& aNetScope = "AnyNet", bool aIsEnabled = true, const std::string& aScope2 = "All" )
    {
        const int         priority = ++m_priorities[aKind];
        const std::string name = aKind + ( priority > 1 ? "_" + std::to_string( priority - 1 ) : "" );

        std::string properties = "|SELECTION=FALSE|LAYER=TOP|LOCKED=FALSE|POLYGONOUTLINE=FALSE|USERROUTED=TRUE"
                                 "|KEEPOUT=FALSE|UNIONINDEX=0|RULEKIND="
                                 + aKind + "|NETSCOPE=" + aNetScope + "|LAYERKIND=SameLayer|SCOPE1EXPRESSION=" + aScope
                                 + "|SCOPE2EXPRESSION=" + aScope2 + "|NAME=" + name + "|ENABLED="
                                 + ( aIsEnabled ? "TRUE" : "FALSE" ) + "|PRIORITY=" + std::to_string( priority )
                                 + "|COMMENT=|UNIQUEID=" + uniqueIdText( name + aScope + aScope2 )
                                 + "|DEFINEDBYLOGICALDOCUMENT=FALSE" + aExtra;

        m_bytes.U16( kindNumber( aKind ) ).Raw( propertyBlock( properties ) );
        m_count++;
    }

    const std::vector<uint8_t>& Data() const { return m_bytes.Data(); }
    uint32_t                    Count() const { return m_count; }

    /**
     * The number each record starts with, which names its kind: Altium writes it before the property text and
     * the kinds this writer emits have the numbers its own files give them. BoardOutlineClearance (63) and MinimumSolderMaskSliver (53) were checked
     * against boards Altium Designer wrote with those rules.
     */
    static uint16_t kindNumber( const std::string& aKind )
    {
        static const std::map<std::string, uint16_t> numbers = { { "Clearance", 0 },
                                                                 { "Width", 2 },
                                                                 { "PlaneConnect", 6 },
                                                                 { "RoutingVias", 11 },
                                                                 { "PlaneClearance", 12 },
                                                                 { "SolderMaskExpansion", 13 },
                                                                 { "PasteMaskExpansion", 14 },
                                                                 { "PolygonConnect", 20 },
                                                                 { "ComponentClearance", 24 },
                                                                 { "HoleSize", 42 },
                                                                 { "HoleToHoleClearance", 52 },
                                                                 { "MinimumSolderMaskSliver", 53 },
                                                                 { "SilkToSolderMaskClearance", 54 },
                                                                 { "SilkToSilkClearance", 55 },
                                                                 { "UnpouredPolygon", 62 },
                                                                 { "BoardOutlineClearance", 63 } };

        auto found = numbers.find( aKind );
        return found == numbers.end() ? 0 : found->second;
    }

private:
    BYTES                      m_bytes;
    uint32_t                   m_count = 0;
    std::map<std::string, int> m_priorities;
};


/// What the file says of a net class or a component class: a name and its members
struct CLASS_RECORD
{
    wxString              name;
    int                   kind = 0; ///< 0 for a net class, 1 for a component class
    bool                  isSuper = false;
    std::vector<wxString> members;
};


std::vector<uint8_t> classRecord( const CLASS_RECORD& aClass )
{
    std::string properties =
            "|SELECTION=FALSE|LAYER=MULTILAYER|LOCKED=FALSE|POLYGONOUTLINE=FALSE|USERROUTED=TRUE"
            "|KEEPOUT=FALSE|UNIONINDEX=0"
            + textProperty( "NAME", aClass.name ) + "|KIND=" + std::to_string( aClass.kind )
            + ( aClass.isSuper ? "|SUPERCLASS=TRUE" : "|SUPERCLASS=FALSE" ) + "|UNIQUEID="
            + uniqueIdText( "class" + std::string( aClass.name.utf8_str() ) + std::to_string( aClass.kind ) );

    for( size_t i = 0; i < aClass.members.size(); i++ )
        properties += textProperty( "M" + std::to_string( i ), aClass.members[i] );

    return propertyBlock( properties );
}

/**
 * A dimension as a record of Dimensions6: the aligned, radial and center kinds, which are the ones the reader maps.
 *
 * @return the record, or nothing when the dimension is of another kind
 */
std::vector<uint8_t> dimensionRecord( const PCB_DIMENSION_BASE& aDimension, int aAltiumLayer )
{
    std::string kind;
    VECTOR2I    arrow = aDimension.GetStart(); // where the reader finds the dimension line
    double      height = 0.0;
    double      angle = 0.0;
    int         referenceCount = 2;

    switch( aDimension.Type() )
    {
    case PCB_DIM_ALIGNED_T:
    {
        kind = "1";

        // The reader puts the crossbar where the line from the first reference to the arrow says, and takes its
        // distance as the height with a sign for the side
        const VECTOR2I start = aDimension.GetStart();
        const VECTOR2I span = aDimension.GetEnd() - start;
        const int      dimensionHeight = static_cast<const PCB_DIM_ALIGNED&>( aDimension ).GetHeight();

        if( dimensionHeight != 0 && span != VECTOR2I( 0, 0 ) )
        {
            VECTOR2I direction = span.Perpendicular().Resize( std::abs( dimensionHeight ) );

            if( ( dimensionHeight > 0 ) != ( direction.Cross( span ) <= 0 ) )
                direction = -direction;

            arrow = start + direction;
        }

        break;
    }

    case PCB_DIM_RADIAL_T:
        kind = "3";
        arrow = aDimension.GetEnd();
        break;

    case PCB_DIM_CENTER_T:
    {
        kind = "7";
        referenceCount = 0;
        arrow = aDimension.GetStart();

        const VECTOR2I target = aDimension.GetEnd() - aDimension.GetStart();
        height = 2.0 * target.EuclideanNorm();

        // The reader turns a vector along the y axis by the angle to find the other end
        if( height > 0 )
        {
            const VECTOR2I along( 0, KiROUND( height / 2.0 ) );
            double         best = 0.0;
            double         bestError = std::numeric_limits<double>::max();

            for( double candidate :
                 { EDA_ANGLE( VECTOR2D( target ) ).AsDegrees() - EDA_ANGLE( VECTOR2D( along ) ).AsDegrees(),
                   EDA_ANGLE( VECTOR2D( along ) ).AsDegrees() - EDA_ANGLE( VECTOR2D( target ) ).AsDegrees() } )
            {
                VECTOR2I turned = along;
                RotatePoint( turned, EDA_ANGLE( candidate, DEGREES_T ) );
                const double error = ( turned - target ).EuclideanNorm();

                if( error < bestError )
                {
                    bestError = error;
                    best = candidate;
                }
            }

            angle = best;
        }

        break;
    }

    default: return {};
    }

    const std::string layer = altiumLayerName( aAltiumLayer );

    std::string properties = "|SELECTION=FALSE|LAYER=" + layer + "|LAYER_V7=" + layer
                             + "|LOCKED=FALSE|POLYGONOUTLINE=FALSE|USERROUTED=TRUE|KEEPOUT=FALSE|UNIONINDEX=0"
                               "|DIMENSIONLAYER="
                             + layer + "|DIMENSIONLOCKED=FALSE|DIMENSIONKIND=" + kind;

    const VECTOR2I text = aDimension.GetTextPos();
    const VECTOR2I secondArrow = arrow + ( aDimension.GetEnd() - aDimension.GetStart() );

    // The bounds of what the dimension draws, as Altium keeps them
    BOX2I bounds( aDimension.GetStart() );
    bounds.Merge( aDimension.GetEnd() );
    bounds.Merge( arrow );
    bounds.Merge( secondArrow );
    bounds.Merge( text );

    properties += "|PRIMITIVELOCK=FALSE|OBJECTID=13|DRCERROR=FALSE|VINDEXFORSAVE=0";
    properties += "|LX=" + milText( shiftedX( bounds.GetLeft() ) ) + "|LY=" + milText( -shiftedY( bounds.GetBottom() ) )
                  + "|HX=" + milText( shiftedX( bounds.GetRight() ) )
                  + "|HY=" + milText( -shiftedY( bounds.GetTop() ) );
    properties += "|X1=" + milText( shiftedX( arrow.x ) ) + "|Y1=" + milText( -shiftedY( arrow.y ) );
    properties += "|X2=" + milText( shiftedX( secondArrow.x ) ) + "|Y2=" + milText( -shiftedY( secondArrow.y ) );
    properties += "|TEXTX=" + milText( shiftedX( text.x ) ) + "|TEXTY=" + milText( -shiftedY( text.y ) );
    properties += "|HEIGHT=" + milText( KiROUND( height ) ) + "|ANGLE=" + degreesText( angle );
    properties += "|LINEWIDTH=" + milText( aDimension.GetLineThickness() );
    properties += "|TEXTHEIGHT=" + milText( aDimension.GetTextSize().y );
    properties += "|TEXTWIDTH=" + milText( aDimension.GetTextSize().x );
    properties += "|FONT=SANSSERIF|STYLE=None";
    properties += "|TEXTLINEWIDTH=" + milText( aDimension.GetTextThickness() );
    properties += "|TEXTPOSITION=Auto|TEXTFORMAT=10";
    properties += "|TEXTPRECISION=" + std::to_string( static_cast<int>( aDimension.GetPrecision() ) );
    properties += aDimension.IsItalic() ? "|ITALIC=TRUE" : "|ITALIC=FALSE";
    properties += "|BOLD=FALSE|USETTFONTS=FALSE|FONTNAME=Arial|TEXTGAP=" + milText( 0 )
                  + "|ARROWSIZE=" + milText( aDimension.GetArrowLength() ) + "|ARROWLINEWIDTH="
                  + milText( aDimension.GetLineThickness() ) + "|ARROWLENGTH=" + milText( aDimension.GetArrowLength() )
                  + "|ARROWPOSITION=Inside|EXTENSIONOFFSET=" + milText( aDimension.GetExtensionOffset() )
                  + "|EXTENSIONLINEWIDTH=" + milText( aDimension.GetLineThickness() )
                  + "|EXTENSIONPICKGAP=" + milText( aDimension.GetExtensionOffset() );

    const char* unitName = "Millimeters";
    const char* unitSuffix = "mm";

    switch( aDimension.GetUnits() )
    {
    case EDA_UNITS::INCH:
        unitName = "Inches";
        unitSuffix = "in";
        break;

    case EDA_UNITS::MILS:
        unitName = "Mils";
        unitSuffix = "mils";
        break;

    default: break;
    }

    properties += std::string( "|TEXTDIMENSIONUNIT=" ) + unitName;
    properties += textProperty( "TEXTPREFIX", aDimension.GetPrefix() );

    if( aDimension.GetUnitsFormat() == DIM_UNITS_FORMAT::NO_SUFFIX )
        properties += textProperty( "TEXTSUFFIX", aDimension.GetSuffix() );
    else
        properties += std::string( "|TEXTSUFFIX=" ) + unitSuffix;

    // Every reference is a point with no object behind it, as the ones of a dimension of a board made in Altium
    // are: -1 for the primitive, the object and the anchor, and the string Altium writes for none
    properties += "|REFERENCES_COUNT=" + std::to_string( referenceCount );

    if( referenceCount == 2 )
    {
        const VECTOR2I points[2] = { aDimension.GetStart(), aDimension.GetEnd() };

        for( int i = 0; i < 2; i++ )
        {
            const std::string prefix = "|REFERENCE" + std::to_string( i );
            properties += prefix + "PRIM=-1" + prefix + "OBJECTID=-1" + prefix + "OBJECTSTRING=NoObject" + prefix
                          + "POINTX=" + milText( shiftedX( points[i].x ) ) + prefix
                          + "POINTY=" + milText( -shiftedY( points[i].y ) ) + prefix + "ANCHOR=-1";
        }
    }

    properties += "|TEXT1X=" + milText( shiftedX( text.x ) ) + "|TEXT1Y=" + milText( -shiftedY( text.y ) )
                  + "|TEXT1ANGLE=" + degreesText( aDimension.GetTextAngleDegrees() ) + "|TEXT1MIRROR=FALSE";

    // The first byte of a record is the kind of dimension, by which Altium makes the object to read it into: a zero
    // there made it read into no object, and ADVPCB.DLL faulted on loading the section
    return BYTES().U8( static_cast<uint8_t>( std::stoi( kind ) ) ).U8( 0 ).Raw( propertyBlock( properties ) ).Data();
}


/// The 3D models a board or a library holds, embedded or linked, and the bodies that place them on their footprints
struct MODEL_ENTRY
{
    std::string       name;
    std::string       id;
    std::vector<char> data;
};


class MODEL_BODIES
{
public:
    /**
     * The bodies of \a aFootprint's models, placed from the footprint where it stands: on a board, with the component
     * \a index it is, and in a library with 0xFFFF and the footprint at the origin, turned to none and not flipped.
     */
    void Add( const FOOTPRINT* footprint, uint16_t index, std::map<wxString, int>& aLosses )
    {
        const bool     isFlipped = footprint->IsFlipped();
        EDA_ANGLE      orientation = footprint->GetOrientation();
        const VECTOR2I footprintPosition = footprint->GetPosition();

        if( isFlipped )
            orientation = -orientation;

        for( const FP_3DMODEL& model : footprint->Models() )
        {
            if( model.m_Filename.IsEmpty() )
                continue;

            if( model.m_Scale.x != 1.0 || model.m_Scale.y != 1.0 || model.m_Scale.z != 1.0 )
                aLosses[wxS( "3D model scale other than 1" )]++;

            if( !model.m_Show )
                aLosses[wxS( "hidden 3D model" )]++;

            std::string modelId;
            wxString    modelName = model.m_Filename;
            bool        isEmbedded = false;

            const wxString embedPrefix = wxS( "kicad-embed://" );

            if( model.m_Filename.StartsWith( embedPrefix ) )
            {
                const wxString                 embeddedName = model.m_Filename.Mid( embedPrefix.length() );
                const EMBEDDED_FILES*          files = footprint->GetEmbeddedFiles();
                EMBEDDED_FILES::EMBEDDED_FILE* embedded = files ? files->GetEmbeddedFile( embeddedName ) : nullptr;

                if( embedded )
                {
                    EMBEDDED_FILES::EMBEDDED_FILE copy = *embedded;

                    if( copy.decompressedData.empty() && !copy.compressedEncodedData.empty() )
                        EMBEDDED_FILES::DecompressAndDecode( copy, true );

                    if( !copy.decompressedData.empty() )
                    {
                        const std::string name = std::string( embeddedName.utf8_str() );
                        const std::string content( copy.decompressedData.begin(), copy.decompressedData.end() );
                        auto              key = std::make_pair( name, content );
                        auto              found = m_modelIndex.find( key );

                        if( found == m_modelIndex.end() )
                        {
                            const int number = static_cast<int>( m_models.size() );
                            m_models.push_back( { name, guidText( "model" + name + std::to_string( number ) ),
                                                  copy.decompressedData } );
                            found = m_modelIndex.emplace( key, number ).first;
                        }

                        modelId = m_models[found->second].id;
                        modelName = embeddedName;
                        isEmbedded = true;
                    }
                }

                if( !isEmbedded )
                {
                    aLosses[wxS( "embedded 3D model whose file is missing" )]++;
                    continue;
                }
            }

            // The reader turns the placement of a body into the offset and rotation of a model; this is its inverse
            double offsetX = model.m_Offset.x;
            double offsetY = model.m_Offset.y;
            RotatePoint( &offsetX, &offsetY, -orientation );

            if( isFlipped )
                offsetY = -offsetY;

            const VECTOR2I bodyPosition( footprintPosition.x + pcbIUScale.mmToIU( offsetX ),
                                         footprintPosition.y - pcbIUScale.mmToIU( offsetY ) );

            // The record as Altium writes a 3D body that places a model: the property bag in Altium's order, then
            // the outline of the body, a count and that many points of two doubles in internal units. A body with
            // no outline list sends Altium's reader into an allocation of whatever follows (GPC_MALLOC).
            const double modelRotationZ = orientation.AsDegrees() - model.m_Rotation.z;

            std::string identifier;
            {
                const std::string stem = std::string( modelName.BeforeLast( '.' ).utf8_str() );

                for( size_t i = 0; i < stem.size(); i++ )
                    identifier += ( i ? "," : "" ) + std::to_string( static_cast<unsigned char>( stem[i] ) );
            }

            std::string properties =
                    "V7_LAYER=MECHANICAL1|NAME= |KIND=0|SUBPOLYINDEX=-1|UNIONINDEX=0|ARCRESOLUTION=0.5mil"
                    "|ISSHAPEBASED=FALSE|CAVITYHEIGHT=0mil|STANDOFFHEIGHT=0mil|OVERALLHEIGHT="
                    + milText( footprint->GetHeight() ) + "|BODYPROJECTION=" + ( isFlipped ? "1" : "0" )
                    + "|ARCRESOLUTION=0.5mil|BODYCOLOR3D=8421504|BODYOPACITY3D="
                    + fmt::format( "{:.3f}", model.m_Opacity ) + "|IDENTIFIER=" + identifier
                    + "|TEXTURE=|TEXTURECENTERX=0mil|TEXTURECENTERY=0mil|TEXTURESIZEX=0mil|TEXTURESIZEY=0mil"
                    + "|TEXTUREROTATION=" + delphiExponent( modelRotationZ ) + "|MODELID="
                    + ( modelId.empty() ? guidText( "linked" + std::string( modelName.utf8_str() ) ) : modelId )
                    + "|MODEL.CHECKSUM=0|MODEL.EMBED=" + ( isEmbedded ? "TRUE" : "FALSE" )
                    + textProperty( "MODEL.NAME", modelName );

            properties += "|MODEL.2D.X=" + milText( shiftedX( bodyPosition.x ) )
                          + "|MODEL.2D.Y=" + milText( -shiftedY( bodyPosition.y ) );
            properties += "|MODEL.2D.ROTATION=0.000";
            properties += "|MODEL.3D.ROTX=" + degreesText( -model.m_Rotation.x );
            properties += "|MODEL.3D.ROTY=" + degreesText( -model.m_Rotation.y );
            properties += "|MODEL.3D.ROTZ=" + degreesText( modelRotationZ );
            properties += "|MODEL.3D.DZ=" + milText( pcbIUScale.mmToIU( model.m_Offset.z ) );
            properties += "|MODEL.MODELTYPE=1|MODEL.MODELSOURCE=Undefined";

            // The outline is where the footprint stands, as a rectangle in the order Altium draws one
            BOX2I outline = footprint->GetBoundingBox( false );

            if( !outline.GetWidth() || !outline.GetHeight() )
                outline.Inflate( pcbIUScale.mmToIU( 0.5 ) );

            const VECTOR2I outlineLow = altiumPoint( VECTOR2I( outline.GetLeft(), outline.GetBottom() ) );
            const VECTOR2I outlineHigh = altiumPoint( VECTOR2I( outline.GetRight(), outline.GetTop() ) );

            BYTES body;
            commonHeader( body, ALTIUM_FIRST_MECHANICAL, FLAGS_SAVED_UNLOCKED, 0xFFFF, index );
            body.U8( 0 ).U8( 0 ).U8( 0 ).U8( 0 ).U8( 0 );
            body.Raw( propertyBlock( properties ) );
            body.U32( 4 );

            for( const auto& [x, y] : { std::pair<int, int>( outlineHigh.x, outlineLow.y ),
                                        std::pair<int, int>( outlineHigh.x, outlineHigh.y ),
                                        std::pair<int, int>( outlineLow.x, outlineHigh.y ),
                                        std::pair<int, int>( outlineLow.x, outlineLow.y ) } )
            {
                body.F64( x ).F64( y );
            }

            m_bodies.U8( 12 ).Block( body.Data() );
            m_bodyCount++;
        }
    }

    /// The bodies written since the last call, and how many they are
    std::vector<uint8_t> TakeBodies( int& aCount )
    {
        aCount = m_bodyCount;
        std::vector<uint8_t> bodies = m_bodies.Data();
        m_bodies = BYTES();
        m_bodyCount = 0;
        return bodies;
    }

    /// The records of the models, which name them for the bodies
    std::vector<uint8_t> ModelRecords() const
    {
        BYTES records;

        for( const MODEL_ENTRY& model : m_models )
        {
            records.Raw( propertyBlock( "|EMBED=TRUE|MODELSOURCE=Undefined|ID=" + model.id
                                        + "|ROTX=0.000|ROTY=0.000|ROTZ=0.000|DZ=0|CHECKSUM=0"
                                        + textProperty( "NAME", wxString::FromUTF8( model.name ) ) ) );
        }

        return records.Data();
    }

    BYTES                                              m_bodies;
    int                                                m_bodyCount = 0;
    std::vector<MODEL_ENTRY>                           m_models;
    std::map<std::pair<std::string, std::string>, int> m_modelIndex;
};


} // namespace


wxString ALTIUM_PCBLIB_WRITER::RuleUniqueId( const wxString& aName, const wxString& aFirstScope,
                                             const wxString& aSecondScope )
{
    return wxString::FromUTF8( uniqueIdText( std::string( aName.utf8_str() ) + std::string( aFirstScope.utf8_str() )
                                             + std::string( aSecondScope.utf8_str() ) ) );
}


std::vector<uint8_t> ALTIUM_PCBLIB_WRITER::Serialize( const std::vector<const FOOTPRINT*>& aPlacedFootprints ) const
{
    m_losses.clear();

    // A library footprint is drawn about its own origin, as it was drawn and not as a board places it: each is
    // written from a copy at the origin, turned to none and on the top side
    std::vector<std::unique_ptr<FOOTPRINT>> localCopies;
    std::vector<const FOOTPRINT*>           aFootprints;

    for( const FOOTPRINT* placed : aPlacedFootprints )
    {
        if( !placed->IsFlipped() && placed->GetOrientation() == ANGLE_0 && placed->GetPosition() == VECTOR2I( 0, 0 ) )
        {
            aFootprints.push_back( placed );
            continue;
        }

        std::unique_ptr<FOOTPRINT> copy( static_cast<FOOTPRINT*>( placed->Clone() ) );

        if( copy->IsFlipped() )
            copy->Flip( copy->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );

        copy->SetOrientation( ANGLE_0 );
        copy->SetPosition( VECTOR2I( 0, 0 ) );
        aFootprints.push_back( copy.get() );
        localCopies.push_back( std::move( copy ) );
    }

    std::set<PCB_LAYER_ID> usedLayers;

    for( const FOOTPRINT* footprint : aFootprints )
        collectLayers( *footprint, usedLayers );

    LAYER_PLAN plan( usedLayers );
    WRITER     writer( m_losses, plan );

    COMPOUND_FILE_WRITER file;
    MODEL_BODIES         modelBodies;

    try
    {
        // FileHeader: the title, the format's version and the library's own identifier
        {
            BYTES header;
            header.U32( 27 ).U8( 27 );
            const std::string title = "PCB 6.0 Binary Library File";
            header.Raw( reinterpret_cast<const uint8_t*>( title.data() ), title.size() );
            header.F64( 5.01 );
            std::string identifier = "RKTCTNLB";
            // Altium writes the length of the text here, as it does before the title, and not the length of the block
            header.U32( static_cast<uint32_t>( identifier.size() ) );
            header.U8( static_cast<uint32_t>( identifier.size() ) );
            header.Raw( reinterpret_cast<const uint8_t*>( identifier.data() ), identifier.size() );
            file.AddStream( "FileHeader", header.Data() );
        }

        // FileVersionInfo: the versions of the format whose files carry a message for the older and newer editor.
        // Every library Altium writes has it, with the same five versions.
        {
            std::string versions = "|COUNT=5";
            const char* names[5] = { "Winter 09", "Winter 09", "Winter 09", "Summer 09", "Release 10" };

            for( int i = 0; i < 5; i++ )
            {
                std::string codes;

                for( const char* character = names[i]; *character; character++ )
                    codes += ( codes.empty() ? "" : "," ) + std::to_string( static_cast<int>( *character ) );

                versions += "|VER" + std::to_string( i ) + "=" + codes + "|FWDMSG" + std::to_string( i ) + "=|BKMSG"
                            + std::to_string( i ) + "=";
            }

            file.AddStorage( "FileVersionInfo" );
            file.AddStream( "FileVersionInfo/Header", BYTES().U32( 1 ).Data() );
            file.AddStream( "FileVersionInfo/Data", propertyBlock( versions ) );
        }

        std::vector<std::string> keys;
        COMPOUND_STORAGE_KEYS    keyMaker( { "FileHeader", "SectionKeys", "Library" }, true );

        for( const FOOTPRINT* footprint : aFootprints )
            keys.push_back( keyMaker.KeyFor( footprint->GetFPID().GetLibItemName().wx_str() ) );

        // SectionKeys names the footprints whose storage name is not their own
        std::vector<size_t> renamed;

        for( size_t i = 0; i < aFootprints.size(); i++ )
        {
            if( wxString::FromUTF8( keys[i].c_str() ) != aFootprints[i]->GetFPID().GetLibItemName().wx_str() )
                renamed.push_back( i );
        }

        if( !renamed.empty() )
        {
            BYTES sectionKeys;
            sectionKeys.U32( static_cast<uint32_t>( renamed.size() ) );

            for( size_t i : renamed )
            {
                sectionKeys.Raw( stringBlock( aFootprints[i]->GetFPID().GetLibItemName().wx_str() ) );
                sectionKeys.Raw( stringBlock( wxString::FromUTF8( keys[i].c_str() ) ) );
            }

            file.AddStream( "SectionKeys", sectionKeys.Data() );
        }

        // Library
        file.AddStorage( "Library" );
        file.AddStream( "Library/Header", BYTES().U32( 1 ).Data() );

        {
            time_t    now = time( nullptr );
            struct tm parts;
            char      date[32];
            char      clock[32];

#ifdef _WIN32
            gmtime_s( &parts, &now );
#else
            gmtime_r( &now, &parts );
#endif
            snprintf( date, sizeof( date ), "%d/%d/%d", parts.tm_mday, parts.tm_mon + 1, parts.tm_year + 1900 );
            snprintf( clock, sizeof( clock ), "%02d:%02d:%02d", parts.tm_hour, parts.tm_min, parts.tm_sec );

            std::string properties =
                    "|HEADER=PCB 6.0 Binary Library File|KIND=Protel_Advanced_PCB_Library|VERSION=3.00";
            properties += std::string( "|DATE=" ) + date + "|TIME=" + clock;

            // The layer stack of a two layer board, as every library Altium writes carries it, then the layer
            // sets and the state of the board's window
            std::set<int> usedAltium = { ALTIUM_TOP, ALTIUM_BOTTOM, ALTIUM_MULTI_LAYER };

            for( PCB_LAYER_ID layer : usedLayers )
            {
                if( const int altiumLayer = plan.Altium( layer ) )
                    usedAltium.insert( altiumLayer );
            }

            // The bodies of 3D models are on the first mechanical layer
            bool hasBodies = false;

            for( const FOOTPRINT* footprint : aFootprints )
            {
                for( const FP_3DMODEL& model : footprint->Models() )
                    hasBodies |= !model.m_Filename.IsEmpty();
            }

            if( hasBodies )
                usedAltium.insert( ALTIUM_FIRST_MECHANICAL );

            LAYER_STACK_WRITER layerStack( plan, 2, std::map<int, STACK_LAYER>(), usedAltium,
                                           "library" + std::to_string( aFootprints.size() ), hasBodies );

            properties += layerStack.Stack();
            properties += plan.LayerTable( 2, nullptr, hasBodies );
            properties += layerStack.Sets();
            properties += "|RECORD=Board|DISPLAYUNIT=1|BOARDVERSION=5.01|VAULTGUID=|FOLDERGUID="
                          "|LIFECYCLEDEFINITIONGUID=|REVISIONNAMINGSCHEMEGUID=";


            BYTES data;
            data.Raw( propertyBlock( properties ) );
            data.U32( static_cast<uint32_t>( aFootprints.size() ) );

            for( const FOOTPRINT* footprint : aFootprints )
                data.Raw( stringBlock( footprint->GetFPID().GetLibItemName().wx_str() ) );

            file.AddStream( "Library/Data", data.Data() );
        }

        {
            std::string table;

            for( const FOOTPRINT* footprint : aFootprints )
            {
                table += "Name=" + latin1( footprint->GetFPID().GetLibItemName().wx_str() )
                         + "|Pad Count=" + std::to_string( footprint->Pads().size() )
                         + "|Height=0|Description=" + latin1( footprint->GetLibDescription() ) + "\r\n";
            }

            file.AddStorage( "Library/ComponentParamsTOC" );
            file.AddStream( "Library/ComponentParamsTOC/Header", BYTES().U32( 1 ).Data() );
            file.AddStream( "Library/ComponentParamsTOC/Data", propertyBlock( table ) );
        }

        file.AddStorage( "Library/LayerKindMapping" );
        file.AddStream( "Library/LayerKindMapping/Header", BYTES().U32( 1 ).Data() );
        {
            BYTES             mapping;
            const std::string version = "1.0";
            mapping.U32( static_cast<uint32_t>( ( version.size() + 1 ) * 2 ) );

            for( char character : version )
                mapping.U16( static_cast<uint8_t>( character ) );

            mapping.U16( 0 );
            mapping.U32( 0 ).U32( 0 );
            file.AddStream( "Library/LayerKindMapping/Data", mapping.Data() );
        }

        file.AddStorage( "Library/PadViaLibrary" );
        file.AddStream( "Library/PadViaLibrary/Header", BYTES().U32( 0 ).Data() );
        file.AddStream( "Library/PadViaLibrary/Data",
                        propertyBlock( "|PADVIALIBRARY.LIBRARYID={00000000-0000-0000-0000-000000000000}"
                                       "|PADVIALIBRARY.LIBRARYNAME=|PADVIALIBRARY.DISPLAYUNITS=1" ) );

        file.AddStream( "Library/EmbeddedFonts", BYTES().U32( 0 ).Data() );

        for( const char* storage : { "Library/ModelsNoEmbed", "Library/Textures" } )
        {
            file.AddStorage( storage );
            file.AddStream( std::string( storage ) + "/Header", BYTES().U32( 0 ).Data() );
            file.AddStream( std::string( storage ) + "/Data", std::vector<uint8_t>() );
        }

        // The footprints
        for( size_t i = 0; i < aFootprints.size(); i++ )
        {
            const FOOTPRINT& footprint = *aFootprints[i];
            const wxString   name = footprint.GetFPID().GetLibItemName().wx_str();

            int                   count = 0;
            std::vector<wxString> wideStrings;
            std::vector<int>      padRecordIndices;
            std::vector<uint8_t>  data = writer.FootprintData( footprint, count, wideStrings, padRecordIndices );

            {
                int bodyCount = 0;
                modelBodies.Add( &footprint, 0xFFFF, m_losses );
                std::vector<uint8_t> bodies = modelBodies.TakeBodies( bodyCount );
                data.insert( data.end(), bodies.begin(), bodies.end() );
                count += bodyCount;
            }


            file.AddStorage( keys[i] );
            file.AddStream( keys[i] + "/Header", BYTES().U32( static_cast<uint32_t>( count ) ).Data() );

            std::string parameters = "|PATTERN=" + latin1( name ) + "|HEIGHT=0mil";

            if( !isLatin1( name ) )
            {
                std::string codes;

                for( wxUniChar character : name )
                    codes += ( codes.empty() ? "" : "," ) + std::to_string( character.GetValue() );

                parameters += "|UNICODE=EXISTS|UNICODE__PATTERN=" + codes;
            }

            wxString description = footprint.GetLibDescription();
            parameters += isLatin1( description ) ? "|DESCRIPTION=" + latin1( description )
                                                  : "|%UTF8%DESCRIPTION=" + std::string( description.utf8_str() );
            parameters += "|ITEMGUID=|REVISIONGUID=";
            file.AddStream( keys[i] + "/Parameters", propertyBlock( parameters ) );

            std::string wide;

            for( size_t textIndex = 0; textIndex < wideStrings.size(); textIndex++ )
            {
                std::string codes;

                for( wxUniChar character : wideStrings[textIndex] )
                    codes += ( codes.empty() ? "" : "," ) + std::to_string( character.GetValue() );

                wide += "|ENCODEDTEXT" + std::to_string( textIndex ) + "=" + codes;
            }

            file.AddStream( keys[i] + "/WideStrings", propertyBlock( wide ) );

            // The identity Altium gives each pad, which it lists apart from the pads
            if( !padRecordIndices.empty() )
            {
                BYTES identities;

                for( int recordIndex : padRecordIndices )
                {
                    identities.Raw( propertyBlock( "|PRIMITIVEINDEX=" + std::to_string( recordIndex )
                                                   + "|PRIMITIVEOBJECTID=Pad|UNIQUEID="
                                                   + uniqueIdText( std::string( name.utf8_str() ) + "/pad"
                                                                   + std::to_string( recordIndex ) ) ) );
                }

                file.AddStorage( keys[i] + "/UniqueIDPrimitiveInformation" );
                file.AddStream( keys[i] + "/UniqueIDPrimitiveInformation/Header",
                                BYTES().U32( static_cast<uint32_t>( padRecordIndices.size() ) ).Data() );
                file.AddStream( keys[i] + "/UniqueIDPrimitiveInformation/Data", identities.Data() );
            }

            file.AddStream( keys[i] + "/Data", data );
        }

        file.AddStorage( "Library/Models" );
        file.AddStream( "Library/Models/Header",
                        BYTES().U32( static_cast<uint32_t>( modelBodies.m_models.size() ) ).Data() );
        file.AddStream( "Library/Models/Data", modelBodies.ModelRecords() );

        for( size_t i = 0; i < modelBodies.m_models.size(); i++ )
            file.AddStream( "Library/Models/" + std::to_string( i ), zlibCompressed( modelBodies.m_models[i].data ) );

        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


bool ALTIUM_PCBLIB_WRITER::IsFreePad( const FOOTPRINT& aFootprint )
{
    return ( aFootprint.GetAttributes() & FP_BOARD_ONLY ) && aFootprint.GetReference().IsEmpty();
}


std::vector<const FOOTPRINT*> ALTIUM_PCBLIB_WRITER::FootprintsOfBoard( const BOARD& aBoard )
{
    std::vector<const FOOTPRINT*> footprints;
    std::set<wxString>            names;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( IsFreePad( *footprint ) )
            continue;

        if( names.insert( footprint->GetFPID().GetLibItemName().wx_str().Lower() ).second )
            footprints.push_back( footprint );
    }

    return footprints;
}


void ALTIUM_PCBLIB_WRITER::Write( const wxString& aFilePath, const std::vector<const FOOTPRINT*>& aFootprints ) const
{
    std::vector<uint8_t> buffer = Serialize( aFootprints );

    FILE* output = wxFopen( aFilePath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );

    size_t written = fwrite( buffer.data(), 1, buffer.size(), output );

    if( fclose( output ) != 0 || written != buffer.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );
}


std::vector<uint8_t> ALTIUM_PCBDOC_WRITER::Serialize( BOARD& aBoard ) const
{
    m_losses.clear();

    // Altium's boards lie in the positive quadrant, with the lower left corner of the outline a thousand mil from the
    // origin as in the boards of Altium's own writing; KiCad's page puts a board at a positive y going down, which is
    // a negative y in Altium. The reader moves a board to the middle of its page whatever it is written at.
    // The box of the outline is the box of its centerline: the board's edge box adds half the width of the outline's
    // line on every side, which put every board a thousand mil and half a line from the origin instead of a thousand
    BOX2I boardEdges = aBoard.GetBoardEdgesBoundingBox();

    {
        SHAPE_POLY_SET centerline;

        if( aBoard.GetBoardPolygonOutlines( centerline, false, nullptr, true ) && centerline.OutlineCount() > 0 )
            boardEdges = centerline.BBox();
    }

    struct SHIFT_GUARD
    {
        explicit SHIFT_GUARD( const VECTOR2I& aShift ) { g_exportShift = aShift; }
        ~SHIFT_GUARD() { g_exportShift = VECTOR2I( 0, 0 ); }
    } shiftGuard( boardEdges.GetWidth() > 0 || boardEdges.GetHeight() > 0
                          ? VECTOR2I( pcbIUScale.MilsToIU( 1000 ) - boardEdges.GetLeft(),
                                      -pcbIUScale.MilsToIU( 1000 ) - boardEdges.GetBottom() )
                          : VECTOR2I( 0, 0 ) );

    // The layers the board uses, and so the mechanical layers its technical layers are written on
    std::set<PCB_LAYER_ID> usedLayers;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
        collectLayers( *footprint, usedLayers );

    for( const BOARD_ITEM* item : aBoard.Drawings() )
        usedLayers.insert( item->GetLayer() );

    usedLayers.erase( Edge_Cuts ); // the outline is the board's, not a layer of primitives

    LAYER_PLAN plan( usedLayers );
    WRITER     writer( m_losses, plan );

    // The nets, by their place in the table
    std::map<int, int>    netIndex;
    std::vector<wxString> netNames;

    for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
    {
        if( net->GetNetCode() <= 0 )
            continue;

        // KiCad names the net of a pin that nothing else joins "unconnected-(...)". Altium gives such a pad no net,
        // and a net on pads of one number in one footprint (a shield pad on two legs) is a net Altium wants joined by
        // copper, as it does not join pads that share a name
        if( net->GetShortNetname().StartsWith( wxS( "unconnected-(" ) ) )
            continue;

        if( netNames.size() >= 0xFFFE )
        {
            m_losses[wxS( "net beyond the 65534 a file holds" )]++;
            continue;
        }

        netIndex[net->GetNetCode()] = static_cast<int>( netNames.size() );
        netNames.push_back( net->GetNetname() );
    }

    writer.SetBoardMode( netIndex );

    // The components, and what they own
    BYTES components;
    int   componentCount = 0;

    std::vector<std::pair<const FOOTPRINT*, uint16_t>> componentFootprints;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( componentCount >= 0xFFFE )
        {
            m_losses[wxS( "footprint beyond the 65534 components a file holds" )]++;
            continue;
        }

        // A free pad is a footprint of its own with no designator, which the reader makes to hold it; it goes back as
        // the free primitive it came from, not as a component
        if( ALTIUM_PCBLIB_WRITER::IsFreePad( *footprint ) )
        {
            writer.BoardFootprint( *footprint, 0xFFFF );
            continue;
        }

        const uint16_t index = static_cast<uint16_t>( componentCount++ );
        const wxString name = footprint->GetFPID().GetLibItemName().wx_str();

        std::string properties =
                "|SELECTION=FALSE|LAYER=" + std::string( footprint->GetLayer() == B_Cu ? "BOTTOM" : "TOP" )
                + "|LOCKED=" + ( footprint->IsLocked() ? "TRUE" : "FALSE" )
                + "|POLYGONOUTLINE=FALSE|USERROUTED=TRUE|KEEPOUT=FALSE|PRIMITIVELOCK=FALSE";
        properties += "|X=" + milText( shiftedX( footprint->GetPosition().x ) )
                      + "|Y=" + milText( -shiftedY( footprint->GetPosition().y ) );

        bool hasUnicode = false;
        properties += unicodeProperty( "PATTERN", name, hasUnicode );
        properties += std::string( "|NAMEON=" ) + ( footprint->Reference().IsVisible() ? "TRUE" : "FALSE" );
        properties += std::string( "|COMMENTON=" ) + ( footprint->Value().IsVisible() ? "TRUE" : "FALSE" );
        properties += "|GROUPNUM=0|COUNT=0|ROTATION=" + degreesText( footprint->GetOrientationDegrees() );
        properties += "|HEIGHT=" + milText( footprint->GetHeight() );
        properties += textProperty( "SOURCEDESIGNATOR", footprint->GetReference() );

        const wxString library = footprint->GetFPID().GetLibNickname().wx_str();

        if( !library.IsEmpty() )
            properties += unicodeProperty( "SOURCEFOOTPRINTLIBRARY", library + wxS( ".PcbLib" ), hasUnicode );

        if( hasUnicode )
            properties += "|UNICODE=EXISTS";

        components.Raw( propertyBlock( properties ) );

        writer.BoardFootprint( *footprint, index );
        componentFootprints.emplace_back( footprint, index );
    }

    // The free primitives
    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        writer.SetOwner( writer.NetOf( track->GetNetCode() ), 0xFFFF, track->IsLocked() );

        switch( track->Type() )
        {
        case PCB_VIA_T: writer.writeVia( *static_cast<const PCB_VIA*>( track ) ); break;

        case PCB_ARC_T:
        {
            const PCB_ARC* arc = static_cast<const PCB_ARC*>( track );
            const int      layer = plan.Altium( arc->GetLayer() );

            if( layer == 0 )
                writer.loss( wxS( "track on a layer with no Altium counterpart" ) );
            else
                writer.writeArcShape( SHAPE_ARC( arc->GetStart(), arc->GetMid(), arc->GetEnd(), arc->GetWidth() ),
                                      arc->GetWidth(), layer );

            break;
        }

        default:
        {
            const int layer = plan.Altium( track->GetLayer() );

            if( layer == 0 )
                writer.loss( wxS( "track on a layer with no Altium counterpart" ) );
            else
                writer.writeTrack( track->GetStart(), track->GetEnd(), track->GetWidth(), layer );

            break;
        }
        }
    }

    writer.SetOwner( 0xFFFF, 0xFFFF );

    BYTES dimensions;
    int   dimensionCount = 0;

    for( const BOARD_ITEM* item : aBoard.Drawings() )
    {
        if( item->Type() == PCB_SHAPE_T )
        {
            if( item->GetLayer() != Edge_Cuts )
                writer.writeShape( *static_cast<const PCB_SHAPE*>( item ) );
        }
        else if( item->Type() == PCB_TEXT_T )
        {
            const PCB_TEXT* text = static_cast<const PCB_TEXT*>( item );
            int             layer = plan.Altium( text->GetLayer() );

            if( !text->IsVisible() )
                writer.loss( wxS( "hidden text" ) );
            else if( layer == 0 || text->GetText().IsEmpty() )
                writer.loss( wxS( "text on a layer with no Altium counterpart" ) );
            else
                writer.writeText( *text, *text, layer, false, false );
        }
        else if( item->Type() == PCB_DIM_ALIGNED_T || item->Type() == PCB_DIM_RADIAL_T
                 || item->Type() == PCB_DIM_CENTER_T )
        {
            const PCB_DIMENSION_BASE& dimension = static_cast<const PCB_DIMENSION_BASE&>( *item );
            const int                 layer = plan.Altium( dimension.GetLayer() );
            std::vector<uint8_t>      record;

            if( layer != 0 )
                record = dimensionRecord( dimension, layer );

            if( record.empty() )
            {
                writer.loss( wxS( "dimension on a layer with no Altium counterpart" ) );
            }
            else
            {
                dimensions.Raw( record );
                dimensionCount++;
            }
        }
        else if( item->Type() == PCB_DIM_ORTHOGONAL_T || item->Type() == PCB_DIM_LEADER_T )
        {
            writer.loss( wxS( "orthogonal or leader dimension (the reader has no counterpart for either)" ) );
        }
        else
        {
            writer.loss( wxS( "board graphic item Altium cannot hold (text box, table or other)" ) );
        }
    }

    // The copper pours: a polygon for each outline on each layer, with the poured copper of each as regions on it
    BYTES polygons;
    int   polygonCount = 0;

    struct CONNECTION_STYLE
    {
        int connect = 0; // 0 direct, 1 relief, 2 none
        int gap = 0;
        int spoke = 0;

        bool operator<( const CONNECTION_STYLE& aOther ) const
        {
            return std::tie( connect, gap, spoke ) < std::tie( aOther.connect, aOther.gap, aOther.spoke );
        }
    };

    std::map<CONNECTION_STYLE, int>                              connectionVotes;
    std::vector<std::pair<CONNECTION_STYLE, std::optional<int>>> zoneSettings;

    // The clearance of a polygon is the one rule that names polygons; the most common of the zones' own is written
    int zoneClearance = 0;

    {
        std::map<int, int> votes;
        int                best = 0;

        for( const ZONE* zone : aBoard.Zones() )
        {
            if( zone->GetIsRuleArea() || zone->IsTeardropArea() || ( zone->GetLayerSet() & LSET::AllCuMask() ).none() )
                continue;

            const std::optional<int> localClearance = zone->GetLocalClearance();

            if( localClearance && *localClearance > 0 && ++votes[*localClearance] > best )
            {
                best = votes[*localClearance];
                zoneClearance = *localClearance;
            }
        }
    }

    // Every keep-out of the board's Keep-Out layer, which Altium's clearance rule holds against the pours: a pour is
    // held to the rule of polygons where there is one, the rule of everything otherwise. KiCad's fills reach a rule
    // area, which it holds to no clearance, so each fill is drawn back from these by that clearance
    SHAPE_POLY_SET pourKeepOuts;
    {
        std::shared_ptr<NETCLASS> defaultClass = aBoard.GetDesignSettings().m_NetSettings->GetDefaultNetclass();
        const int                 pourKeepOutClearance =
                zoneClearance > 0
                        ? zoneClearance
                        : defaultClass->GetClearanceOpt().value_or( aBoard.GetDesignSettings().m_MinClearance );

        auto addKeepOut = [&]( const ZONE* aZone )
        {
            if( aZone->GetIsRuleArea() && isKeepOutLayerArea( *aZone ) )
            {
                SHAPE_POLY_SET outline = aZone->GetBoardOutline();
                outline.Unfracture();
                pourKeepOuts.Append( outline );
            }
        };

        for( const ZONE* zone : aBoard.Zones() )
            addKeepOut( zone );

        for( const FOOTPRINT* footprint : aBoard.Footprints() )
        {
            for( const ZONE* zone : footprint->Zones() )
                addKeepOut( zone );
        }

        pourKeepOuts.Simplify();
        pourKeepOuts.Inflate( pourKeepOutClearance + POUR_RETREAT + KEEP_OUT_ARC_ERROR,
                              CORNER_STRATEGY::ROUND_ALL_CORNERS, KEEP_OUT_ARC_ERROR );
    }

    // The reader makes a zone's priority the highest pour index there is less its own, so the order is written upside
    // down; a lowest priority above 0 comes back as 0 with the order kept
    unsigned highestPriority = 0;
    unsigned lowestPriority = std::numeric_limits<unsigned>::max();

    for( const ZONE* zone : aBoard.Zones() )
    {
        if( !zone->GetIsRuleArea() && ( zone->GetLayerSet() & LSET::AllCuMask() ).any() )
        {
            highestPriority = std::max( highestPriority, zone->GetAssignedPriority() );
            lowestPriority = std::min( lowestPriority, zone->GetAssignedPriority() );
        }
    }

    if( lowestPriority > 0 && lowestPriority != std::numeric_limits<unsigned>::max() )
        m_losses[wxS( "zone priorities (the lowest comes back as 0, the order kept)" )]++;

    for( const ZONE* zone : aBoard.Zones() )
    {
        if( zone->GetIsRuleArea() )
        {
            writer.writeRuleArea( *zone );
            continue;
        }

        const LSET copper = zone->GetLayerSet() & LSET::AllCuMask();

        if( copper.none() )
        {
            writer.loss( wxS( "zone on no copper layer" ) );
            continue;
        }

        if( zone->IsTeardropArea() )
        {
            writer.loss( wxS( "teardrop zone" ) );
            continue;
        }

        CONNECTION_STYLE style;

        switch( zone->GetPadConnection() )
        {
        case ZONE_CONNECTION::FULL: style.connect = 0; break;
        case ZONE_CONNECTION::NONE: style.connect = 2; break;
        default: style.connect = 1; break;
        }

        if( zone->GetPadConnection() == ZONE_CONNECTION::THT_THERMAL )
            writer.loss( wxS( "zone that connects through-hole pads only with relief" ) );

        style.gap = zone->GetThermalReliefGap();
        style.spoke = zone->GetThermalReliefSpokeWidth();
        zoneSettings.emplace_back( style, zone->GetLocalClearance() );

        // What a polygon holds of them: dead copper removal (islands "always") and the narrowest neck (the zone's minimum
        // width); not the corner style, nor removal of islands below an area
        writer.loss( wxS( "zone corner style and removal of islands by area (polygons keep none of them)" ) );

        const bool isHatched = zone->GetFillMode() == ZONE_FILL_MODE::HATCH_PATTERN;

        if( isHatched )
        {
            const double degrees = std::fmod( std::abs( zone->GetHatchOrientation().AsDegrees() ), 90.0 );

            if( degrees > 0.001 && std::abs( degrees - 45.0 ) > 0.001 )
                writer.loss( wxS( "hatch orientation other than 0 or 45 degrees" ) );
        }

        // The reader grows a hatched polygon's outline by half the track, as Altium draws it
        SHAPE_POLY_SET outlines = *zone->Outline();

        if( isHatched )
        {
            outlines.Deflate( zone->GetHatchThickness() / 2, CORNER_STRATEGY::CHAMFER_ACUTE_CORNERS, ARC_HIGH_DEF );
        }

        for( PCB_LAYER_ID layer : copper )
        {
            const int altiumLayer = plan.Altium( layer );

            for( int outlineIndex = 0; outlineIndex < outlines.OutlineCount(); outlineIndex++ )
            {
                const SHAPE_LINE_CHAIN& outline = outlines.COutline( outlineIndex );

                if( outline.PointCount() < 3 )
                    continue;

                if( polygonCount >= 0xFFFE )
                {
                    writer.loss( wxS( "polygon beyond the 65534 a file holds" ) );
                    continue;
                }

                const uint16_t    polygon = static_cast<uint16_t>( polygonCount++ );
                const uint16_t    net = writer.NetOf( zone->GetNetCode() );
                const std::string layerName = altiumLayerName( altiumLayer );

                std::string properties =
                        "|SELECTION=FALSE|LAYER=" + layerName + "|LAYER_V7=" + layerName + std::string( "|LOCKED=" )
                        + ( zone->IsLocked() ? "TRUE" : "FALSE" )
                        + "|POLYGONOUTLINE=FALSE|USERROUTED=TRUE|KEEPOUT=FALSE|UNIONINDEX=0|NET="
                        + std::to_string( net ) + "|POLYGONTYPE=Polygon|POURINDEX="
                        + std::to_string( highestPriority - zone->GetAssignedPriority() ) + "|REMOVEDEAD="
                        + ( zone->GetIslandRemovalMode() == ISLAND_REMOVAL_MODE::ALWAYS ? "TRUE" : "FALSE" )
                        + "|REMOVENECKS=TRUE|NECKWIDTHTHRESHOLD=" + milText( zone->GetMinThickness() )
                        + "|USEOCTAGONS=FALSE|MINPRIMLENGTH=3.0000mil"
                          "|AVOIDOBSTACLES=TRUE|POUROVER=SameNet";

                if( isHatched )
                {
                    const double degrees = std::fmod( std::abs( zone->GetHatchOrientation().AsDegrees() ), 90.0 );

                    properties += "|GRIDSIZE=" + milText( zone->GetHatchGap() + zone->GetHatchThickness() )
                                  + "|TRACKWIDTH=" + milText( zone->GetHatchThickness() )
                                  + "|HATCHSTYLE=" + ( std::abs( degrees - 45.0 ) < 1.0 ? "45Degree" : "90Degree" );
                }
                else
                {
                    properties += "|GRIDSIZE=" + milText( 254000 ) + "|TRACKWIDTH=" + milText( zone->GetMinThickness() )
                                  + "|HATCHSTYLE=Solid";
                }

                if( !zone->GetZoneName().IsEmpty() )
                    properties += textProperty( "NAME", zone->GetZoneName() );

                const std::vector<OUTLINE_VERTEX> vertices = outlineVertices( outline );
                properties += "|POINTCOUNT=" + std::to_string( vertices.size() ) + vertexProperties( vertices );
                polygons.Raw( propertyBlock( properties ) );

                // Its poured copper, if the zone has been filled: the part of each fill that lies in this outline
                if( zone->IsFilled() && zone->HasFilledPolysForLayer( layer ) )
                {
                    SHAPE_POLY_SET fill = *zone->GetFilledPolysList( layer );
                    fill.Unfracture();

                    // KiCad's fill is a polyline through the offset of each pad: where a straight edge cuts a corner
                    // of the offset circle it falls inside the clearance by up to a tenth of a micron, and Altium
                    // checks a pour against its rule to a thousandth of a mil. The copper is drawn back that far
                    // and a little more, so that it meets the rule as written and not just KiCad's own
                    fill.Deflate( POUR_RETREAT, CORNER_STRATEGY::CHAMFER_ALL_CORNERS, ARC_HIGH_DEF );

                    // Altium holds the keep-out the fill reaches to the rule's clearance, as it does a track
                    if( pourKeepOuts.OutlineCount() > 0 )
                        fill.BooleanSubtract( pourKeepOuts );

                    if( outlines.OutlineCount() > 1 )
                    {
                        SHAPE_POLY_SET here( outline );
                        fill.BooleanIntersection( here );
                    }

                    writer.SetOwner( net, 0xFFFF, zone->IsLocked() );
                    writer.SetPolygon( polygon );
                    writer.writePouredRegion( fill, altiumLayer );
                    writer.SetPolygon( 0xFFFF );
                    writer.SetOwner( 0xFFFF, 0xFFFF );
                }
            }
        }
    }

    if( !aBoard.Groups().empty() )
        m_losses[wxS( "group" )] += static_cast<int>( aBoard.Groups().size() );

    // The outline, and the cutouts inside it
    SHAPE_POLY_SET              outlines;
    std::vector<OUTLINE_VERTEX> boardVertices;

    BYTES    boardRegion;
    uint32_t boardRegionCount = 0;

    if( aBoard.GetBoardPolygonOutlines( outlines, false, nullptr, true ) && outlines.OutlineCount() > 0 )
    {
        boardVertices = outlineVertices( outlines.COutline( 0 ) );

        // Altium closes its outline with one more vertex, a point where the outline began
        if( !boardVertices.empty() )
        {
            OUTLINE_VERTEX closing;
            closing.position = boardVertices.front().position;
            boardVertices.push_back( closing );
        }

        if( outlines.OutlineCount() > 1 )
            m_losses[wxS( "board outline beyond the first" )] += outlines.OutlineCount() - 1;

        for( int holeIndex = 0; holeIndex < outlines.HoleCount( 0 ); holeIndex++ )
        {
            std::vector<OUTLINE_VERTEX> cutout = outlineVertices( outlines.CHole( 0, holeIndex ) );

            if( cutout.size() >= 2 )
            {
                auto& stream = writer.Streams()[RECORD_REGION];
                writeOutlineRegion( writer, stream.bytes, stream.count, cutout, ALTIUM_MULTI_LAYER, true );
            }
        }
    }

    // The layer stack: the copper layers are the top, the mid layers there are and the bottom
    const int copperCount = std::clamp( aBoard.GetCopperLayerCount(), 2, 32 );

    std::vector<int> copperNumbers;

    for( int layer = 1; layer <= copperCount - 1; layer++ )
        copperNumbers.push_back( layer );

    copperNumbers.push_back( 32 );

    std::map<int, STACK_LAYER> stack = stackLayers( aBoard, plan, copperCount, copperNumbers );

    // The layers something is on, which Altium lists as the layers of the board
    std::set<int> usedAltium = { ALTIUM_TOP, ALTIUM_BOTTOM, ALTIUM_MULTI_LAYER };

    {
        auto markUsed = [&]( PCB_LAYER_ID aLayer )
        {
            if( const int altiumLayer = plan.Altium( aLayer ) )
                usedAltium.insert( altiumLayer );
        };

        for( PCB_LAYER_ID layer : usedLayers )
            markUsed( layer );

        for( const PCB_TRACK* track : aBoard.Tracks() )
        {
            if( track->Type() != PCB_VIA_T )
                markUsed( track->GetLayer() );
        }

        for( const ZONE* zone : aBoard.Zones() )
        {
            for( PCB_LAYER_ID layer : zone->GetLayerSet().Seq() )
                markUsed( layer );
        }
    }

    const std::string stackSeed = "stack" + std::to_string( netNames.size() ) + "/" + std::to_string( componentCount );
    bool              hasBodies = false;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( const FP_3DMODEL& model : footprint->Models() )
            hasBodies |= !model.m_Filename.IsEmpty();
    }

    if( hasBodies )
        usedAltium.insert( ALTIUM_FIRST_MECHANICAL );

    LAYER_STACK_WRITER layerStack( plan, copperCount, stack, usedAltium, stackSeed, hasBodies );

    // The region that is the board, in the stack's name: Altium takes the shape of the board from it
    if( outlines.OutlineCount() > 0 )
    {
        const SHAPE_LINE_CHAIN& chain = outlines.COutline( 0 );

        BYTES body;
        commonHeader( body, 56, FLAGS_SAVED_UNLOCKED );
        body.U8( 0 ).U8( 0 ).U8( 0 ).U8( 0 ).U8( 0 );
        body.Raw( propertyBlock( "V7_LAYER=MULTILAYER|NAME=Default Layer Stack Region|LAYER=KEEPOUT|KEEPOUT=TRUE"
                                 "|ISBOARDCUTOUT=TRUE|KIND=0|SUBPOLYINDEX=-1|UNIONINDEX=0|ARCRESOLUTION=0.5mil"
                                 "|ISSHAPEBASED=FALSE|CAVITYHEIGHT=0mil|OBJECTKIND=BoardRegion|BENDINGLINECOUNT=0"
                                 "|LOCKED3D=FALSE|LAYERSTACKID="
                                 + layerStack.StackId() ) );
        body.U32( static_cast<uint32_t>( chain.PointCount() ) );

        for( int i = 0; i < chain.PointCount(); i++ )
        {
            const VECTOR2I point = altiumPoint( chain.CPoint( i ) );
            body.F64( point.x ).F64( point.y );
        }

        boardRegion.U8( RECORD_REGION ).Block( body.Data() );
        boardRegionCount = 1;
    }

    // Board6
    std::string board = "|SELECTION=FALSE|LAYER=UNKNOWN|LOCKED=FALSE|POLYGONOUTLINE=FALSE|USERROUTED=TRUE|KEEPOUT=FALSE"
                        "|UNIONINDEX=0|FILENAME=|KIND=Protel_Advanced_PCB|VERSION=5.01";

    {
        time_t    now = time( nullptr );
        struct tm parts;
        char      date[32];
        char      clock[32];

#ifdef _WIN32
        gmtime_s( &parts, &now );
#else
        gmtime_r( &now, &parts );
#endif
        snprintf( date, sizeof( date ), "%d/%d/%d", parts.tm_mday, parts.tm_mon + 1, parts.tm_year + 1900 );
        snprintf( clock, sizeof( clock ), "%d:%02d:%02d", parts.tm_hour, parts.tm_min, parts.tm_sec );
        board += std::string( "|DATE=" ) + date + "|TIME=" + clock;
    }

    const VECTOR2I origin = aBoard.GetDesignSettings().GetAuxOrigin();
    board += "|ORIGINX=" + milText( shiftedX( origin.x ) ) + "|ORIGINY=" + milText( -shiftedY( origin.y ) );

    // The sheet is the 10 by 8 inch sheet of the boards of Altium's writing, at the corner of the outline, or larger
    // where the board does not fit; the saved view shows the sheet
    {
        const int left = shiftedX( boardEdges.GetLeft() );
        const int low = -shiftedY( boardEdges.GetBottom() );
        const int width =
                std::max<int>( pcbIUScale.MilsToIU( 10000 ), boardEdges.GetWidth() + pcbIUScale.MilsToIU( 1000 ) );
        const int height =
                std::max<int>( pcbIUScale.MilsToIU( 8000 ), boardEdges.GetHeight() + pcbIUScale.MilsToIU( 1000 ) );

        board += "|SHEETX=" + milText( left ) + "|SHEETY=" + milText( low );
        board += "|SHEETWIDTH=" + milText( width ) + "|SHEETHEIGHT=" + milText( height );

        // The sheet is not drawn and cannot be moved, as in every board of Altium's writing; a board that says
        // nothing about it leaves Altium to take the sheet for the extent of the document
        board += "|SHOWSHEET=FALSE|LOCKSHEET=TRUE";

        // The window, in the units of a tenth of a micro-inch, for the 626 by 573 pixel view the files of Altium's
        // writing keep. It shows the whole sheet, as the view Fit Document returns to: the board is nearly always a
        // part of the sheet, and Fit Board finds it from the outline without the saved view
        const double viewAspect = 626.0 / 573.0;
        double       halfWidth = width / 2.0;
        double       halfHeight = height / 2.0;

        if( halfWidth / viewAspect > halfHeight )
            halfHeight = halfWidth / viewAspect;
        else
            halfWidth = halfHeight * viewAspect;

        const double centerX = toAltiumDouble( left + width / 2.0 );
        const double centerY = toAltiumDouble( low + height / 2.0 );

        board += "|CURRENT2D3DVIEWSTATE=2D|VP.LX="
                 + std::to_string( std::lround( centerX - toAltiumDouble( halfWidth ) ) )
                 + "|VP.HX=" + std::to_string( std::lround( centerX + toAltiumDouble( halfWidth ) ) )
                 + "|VP.LY=" + std::to_string( std::lround( centerY - toAltiumDouble( halfHeight ) ) )
                 + "|VP.HY=" + std::to_string( std::lround( centerY + toAltiumDouble( halfHeight ) ) )
                 + "|VIEWSIZE.X=626|VIEWSIZE.Y=573";
    }

    board += layerStack.Stack();
    board += plan.LayerTable( copperCount, &stack, hasBodies );
    board += layerStack.Sets();

    board += vertexProperties( boardVertices );

    // The net classes, and the component classes
    BYTES classes;
    int   classCount = 0;

    BOARD_DESIGN_SETTINGS&        settings = aBoard.GetDesignSettings();
    std::shared_ptr<NET_SETTINGS> netSettings = settings.m_NetSettings;

    std::vector<std::pair<std::string, std::shared_ptr<NETCLASS>>> namedClasses; // the classes with rules of their own

    {
        CLASS_RECORD everyNet;
        everyNet.name = wxS( "All Nets" );
        everyNet.isSuper = true;
        everyNet.members = netNames;
        classes.Raw( classRecord( everyNet ) );
        classCount++;

        for( const auto& [name, netclass] : netSettings->GetNetclasses() )
        {
            if( netclass->IsDefault() )
                continue;

            CLASS_RECORD record;
            record.name = name;

            for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
            {
                if( netIndex.count( net->GetNetCode() ) == 0 )
                    continue;

                std::shared_ptr<NETCLASS> effective = netSettings->GetEffectiveNetClass( net->GetNetname() );

                if( !effective )
                    continue;

                bool isMember = effective.get() == netclass.get();

                for( const NETCLASS* constituent : effective->GetConstituentNetclasses() )
                    isMember |= constituent == netclass.get();

                if( isMember )
                    record.members.push_back( net->GetNetname() );
            }

            classes.Raw( classRecord( record ) );
            classCount++;

            if( name.Contains( wxS( "'" ) ) )
                m_losses[wxS( "net class with an apostrophe in its name (its rules are not written)" )]++;
            else
                namedClasses.emplace_back( std::string( name.utf8_str() ), netclass );

            if( netclass->HasDiffPairWidth() || netclass->HasDiffPairGap() || netclass->HasDiffPairViaGap() )
                m_losses[wxS( "net class differential pair width or gap" )]++;
        }

        std::map<wxString, std::vector<wxString>> componentClasses;
        std::vector<wxString>                     designators;

        for( const auto& [footprint, index] : componentFootprints )
        {
            const wxString reference = footprint->GetReference();

            if( reference.IsEmpty() )
                continue;

            designators.push_back( reference );

            const COMPONENT_CLASS* componentClass = footprint->GetComponentClass();

            if( !componentClass || componentClass->IsEmpty() )
                continue;

            if( componentClass->GetConstituentClasses().empty() )
            {
                componentClasses[componentClass->GetName()].push_back( reference );
            }
            else
            {
                for( const COMPONENT_CLASS* constituent : componentClass->GetConstituentClasses() )
                    componentClasses[constituent->GetName()].push_back( reference );
            }
        }

        if( !componentClasses.empty() )
        {
            CLASS_RECORD everyComponent;
            everyComponent.name = wxS( "All Components" );
            everyComponent.kind = 1;
            everyComponent.isSuper = true;
            everyComponent.members = designators;
            classes.Raw( classRecord( everyComponent ) );
            classCount++;

            for( const auto& [name, members] : componentClasses )
            {
                CLASS_RECORD record;
                record.name = name;
                record.kind = 1;
                record.members = members;
                classes.Raw( classRecord( record ) );
                classCount++;
            }
        }
    }

    // The pad classes the custom rules of the board name, with the clearance they are given
    const std::vector<PAD_CLEARANCE_RULE> padRules = padClearanceRules( aBoard );

    for( const PAD_CLEARANCE_RULE& padRule : padRules )
    {
        if( padRule.members.empty() )
            continue;

        CLASS_RECORD record;
        record.name = wxString::FromUTF8( padRule.name );
        record.kind = 3;

        for( const std::string& member : padRule.members )
            record.members.push_back( wxString::FromUTF8( member ) );

        classes.Raw( classRecord( record ) );
        classCount++;
    }

    // The design rules: what the reader turns back into the board's minimums and net classes
    RULE_RECORDS rules;

    {
        constexpr int NO_LIMIT = 254000000; // 10000 mil: Altium rules want a limit, KiCad has none

        std::shared_ptr<NETCLASS> defaultClass = netSettings->GetDefaultNetclass();

        const int clearance = defaultClass->GetClearanceOpt().value_or( settings.m_MinClearance );
        const int trackWidth = defaultClass->GetTrackWidthOpt().value_or( settings.m_TrackMinWidth );
        const int viaDiameter = defaultClass->GetViaDiameterOpt().value_or( settings.m_ViasMinSize );
        const int viaDrill = defaultClass->GetViaDrillOpt().value_or( settings.m_MinThroughDrill );

        // The reader sets the board's smallest clearance from the clearance of everything, as it does the default
        // class's
        if( clearance != settings.m_MinClearance )
            m_losses[wxS( "board minimum clearance other than the default net class clearance" )]++;

        auto scopeOf = []( const std::string& aName )
        {
            return "InNetClass('" + aName + "')";
        };

        auto clearanceProperties = []( int aGap )
        {
            return "|GAP=" + milText( aGap ) + "|GENERICCLEARANCE=" + milText( aGap )
                   + "|IGNOREPADTOPADCLEARANCEINFOOTPRINT=FALSE|OBJECTCLEARANCES=";
        };

        // Pads that are meant to lie against each other, as the importer writes them: first, so their rule wins
        for( const PAD_CLEARANCE_RULE& padRule : padRules )
        {
            const std::string scope = "InPadClass('" + padRule.name + "')";

            if( padRule.members.empty() )
            {
                rules.Add( "Clearance", padRule.firstScope, clearanceProperties( padRule.clearance ), "DifferentNets",
                           true, padRule.secondScope );
            }
            else
            {
                rules.Add( "Clearance", scope, clearanceProperties( padRule.clearance ), "DifferentNets", true, scope );
            }
        }

        for( const auto& [name, netclass] : namedClasses )
        {
            if( netclass->HasClearance() )
                rules.Add( "Clearance", scopeOf( name ), clearanceProperties( netclass->GetClearance() ),
                           "DifferentNets" );
        }

        // The clearance of a polygon is the one rule that names polygons: the most common of the zones' own, voted above
        if( zoneClearance > 0 )
            rules.Add( "Clearance", "InPolygon", clearanceProperties( zoneClearance ), "DifferentNets" );

        rules.Add( "Clearance", "All", clearanceProperties( clearance ), "DifferentNets" );

        auto widthProperties = [&]( int aMinimum, int aPreferred )
        {
            return "|MAXLIMIT=" + milText( std::max( aPreferred, NO_LIMIT ) ) + "|MINLIMIT=" + milText( aMinimum )
                   + "|PREFEREDWIDTH=" + milText( aPreferred );
        };

        for( const auto& [name, netclass] : namedClasses )
        {
            if( netclass->HasTrackWidth() )
            {
                rules.Add( "Width", scopeOf( name ),
                           widthProperties( std::min( netclass->GetTrackWidth(), settings.m_TrackMinWidth ),
                                            netclass->GetTrackWidth() ) );
            }
        }

        rules.Add( "Width", "All", widthProperties( settings.m_TrackMinWidth, trackWidth ) );

        auto viaProperties = [&]( int aDiameter, int aDrill, int aMinimumDiameter, int aMinimumDrill )
        {
            return "|HOLEWIDTH=" + milText( aDrill ) + "|WIDTH=" + milText( aDiameter )
                   + "|VIASTYLE=Through Hole|MINHOLEWIDTH=" + milText( aMinimumDrill ) + "|MINWIDTH="
                   + milText( aMinimumDiameter ) + "|MAXHOLEWIDTH=" + milText( std::max( aDrill, NO_LIMIT ) )
                   + "|MAXWIDTH=" + milText( std::max( aDiameter, NO_LIMIT ) );
        };

        for( const auto& [name, netclass] : namedClasses )
        {
            if( netclass->HasViaDiameter() || netclass->HasViaDrill() )
            {
                const int diameter = netclass->GetViaDiameterOpt().value_or( viaDiameter );
                const int drill = netclass->GetViaDrillOpt().value_or( viaDrill );

                rules.Add( "RoutingVias", scopeOf( name ),
                           viaProperties( diameter, drill, std::min( diameter, settings.m_ViasMinSize ),
                                          std::min( drill, settings.m_MinThroughDrill ) ) );
            }
        }

        rules.Add( "RoutingVias", "All",
                   viaProperties( viaDiameter, viaDrill, settings.m_ViasMinSize, settings.m_MinThroughDrill ) );

        rules.Add( "HoleSize", "All",
                   "|ABSOLUTEVALUES=TRUE|MAXLIMIT=" + milText( NO_LIMIT ) + "|MINLIMIT="
                           + milText( settings.m_MinThroughDrill ) + "|MAXPERCENT=80.000|MINPERCENT=20.000" );
        rules.Add( "HoleToHoleClearance", "All",
                   "|GAP=" + milText( settings.m_HoleToHoleMin ) + "|ALLOWSTACKEDMICROVIAS=TRUE" );

        // The checks the designs this was compared with switch off, which Altium switches on again when it fills in
        // the rules a file lacks: KiCad has no counterpart of any of the three
        rules.Add( "SilkToSilkClearance", "All", "|SILKTOSILKCLEARANCE=10mil", "AnyNet", false );
        rules.Add( "SilkToSolderMaskClearance", "IsPad", "|MINSILKSCREENTOMASKGAP=10mil|CLEARANCETOEXPOSEDCOPPER=TRUE",
                   "AnyNet", false );
        rules.Add( "ComponentClearance", "All", "|GAP=10mil|COLLISIONCHECKMODE=3|VERTICALGAP=10mil|SHOWDISTANCES=FALSE",
                   "DifferentNets", false );
        // KiCad's clearance to the edge is the clearance of copper to it: pads, vias and the tracks, arcs, regions and
        // fills on the copper layers; silkscreen, courtyards and the like may touch the edge
        {
            std::string onCopper;

            for( int number : copperNumbers )
            {
                auto              found = stack.find( number );
                const std::string name = found != stack.end() && !found->second.name.empty()
                                                 ? found->second.name
                                                 : defaultLayerName( number );
                onCopper += ( onCopper.empty() ? "" : " Or " ) + std::string( "OnLayer('" ) + name + "')";
            }

            rules.Add( "BoardOutlineClearance",
                       "(IsPad Or IsVia Or ((IsTrack Or IsArc Or IsRegion Or IsFill) And (" + onCopper + ")))",
                       clearanceProperties( settings.m_CopperEdgeClearance )
                               // The matrix of the objects the board outline is measured to, as Altium writes it
                               + "ClearanceObj_Arc-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_Track-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_SMDPad-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_THPad-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_Via-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_Fill-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_Poly-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_Region-ClearanceObj_SplitContinuation:0;"
                                 "ClearanceObj_Text-ClearanceObj_SplitContinuation:0",
                       "DifferentNets" );
        }

        // Altium switches this check on when a file has no rule; KiCad's own minimum is what the board keeps
        rules.Add( "MinimumSolderMaskSliver", "All",
                   "|MINSOLDERMASKWIDTH=" + milText( settings.m_SolderMaskMinWidth ) );
        rules.Add( "SolderMaskExpansion", "All",
                   "|EXPANSION=" + milText( settings.m_SolderMaskExpansion ) + "|ISTENTINGTOP=FALSE" );
        rules.Add( "PasteMaskExpansion", "All", "|EXPANSION=" + milText( settings.m_SolderPasteMargin ) );

        if( settings.m_SolderPasteMarginRatio != 0.0 )
            m_losses[wxS( "solder paste margin as a ratio of the pad" )]++;

        if( !zoneSettings.empty() )
        {
            // A polygon keeps no settings of its own for these, only the rules say: the most common is written
            for( const auto& [style, localClearance] : zoneSettings )
                connectionVotes[style]++;

            CONNECTION_STYLE common = connectionVotes.begin()->first;
            int              votes = 0;

            for( const auto& [style, count] : connectionVotes )
            {
                if( count > votes )
                {
                    common = style;
                    votes = count;
                }
            }

            for( const auto& [style, localClearance] : zoneSettings )
            {
                if( style.connect != common.connect
                    || ( style.connect == 1 && ( style.gap != common.gap || style.spoke != common.spoke ) ) )
                {
                    m_losses[wxS( "zone whose pad connection or thermal relief differs from the common one" )]++;
                }

                if( localClearance && *localClearance > 0 && *localClearance != zoneClearance )
                    m_losses[wxS( "zone clearance other than the most common one" )]++;

                if( !localClearance || *localClearance <= 0 )
                    m_losses[wxS( "zone with no clearance of its own (it takes the one of the polygon rule)" )]++;
            }

            static const char* const styles[3] = { "Direct", "Relief", "NoConnect" };

            rules.Add( "PolygonConnect", "All",
                       std::string( "|CONNECTSTYLE=" ) + styles[common.connect]
                               + "|RELIEFCONDUCTORWIDTH=" + milText( common.spoke )
                               + "|RELIEFENTRIES=4|POLYGONRELIEFANGLE=90 Angle|AIRGAPWIDTH=" + milText( common.gap ) );
            rules.Add( "PlaneClearance", "All", "|CLEARANCE=" + milText( clearance ) );
        }
    }

    // The 3D models, embedded or linked, and the bodies that place them on their components
    MODEL_BODIES modelBodies;

    for( const auto& [footprint, index] : componentFootprints )
        modelBodies.Add( footprint, index, m_losses );

    // The streams
    COMPOUND_FILE_WRITER file;

    try
    {
        file.AddStream( "FileHeader",
                        [&]()
                        {
                            BYTES header;
                            header.U32( 19 );

                            for( char character : std::string( "PCB 5.0 Bi" ) )
                                header.U16( static_cast<uint8_t>( character ) );

                            return header.Data();
                        }() );

        {
            BYTES             header;
            const std::string title = "PCB 6.0 Binary File";
            const std::string guid =
                    guidText( "board" + std::to_string( netNames.size() ) + "/" + std::to_string( componentCount ) );
            header.U32( 19 ).U8( 19 );
            header.Raw( reinterpret_cast<const uint8_t*>( title.data() ), title.size() );
            header.F64( 5.01 );
            header.U32( static_cast<uint32_t>( guid.size() ) ).U8( static_cast<uint32_t>( guid.size() ) );
            header.Raw( reinterpret_cast<const uint8_t*>( guid.data() ), guid.size() );
            file.AddStream( "FileHeaderSix", header.Data() );
        }

        auto addStream = [&]( const std::string& aName, uint32_t aCount, const std::vector<uint8_t>& aData )
        {
            file.AddStorage( aName );
            file.AddStream( aName + "/Header", BYTES().U32( aCount ).Data() );
            file.AddStream( aName + "/Data", aData );
        };

        addStream( "Board6", 1, propertyBlock( board ) );

        {
            BYTES nets;

            for( const wxString& name : netNames )
            {
                nets.Raw( propertyBlock( "|SELECTION=FALSE|LAYER=TOP|LOCKED=FALSE|POLYGONOUTLINE=FALSE"
                                         "|USERROUTED=TRUE|KEEPOUT=FALSE|UNIONINDEX=0|PRIMITIVELOCK=FALSE"
                                         + textProperty( "NAME", name )
                                         + "|VISIBLE=TRUE|LOOPREMOVAL=TRUE|OVERRIDECOLORFORDRAW=FALSE|UNIQUEID="
                                         + uniqueIdText( "net" + std::string( name.utf8_str() ) )
                                         + "|JUMPERSVISIBLE=TRUE" ) );
            }

            addStream( "Nets6", static_cast<uint32_t>( netNames.size() ), nets.Data() );
        }

        addStream( "Components6", static_cast<uint32_t>( componentCount ), components.Data() );

        // Primitives, one stream a kind
        const std::vector<std::pair<int, std::string>> kinds = { { RECORD_ARC, "Arcs6" },
                                                                 { RECORD_PAD, "Pads6" },
                                                                 { RECORD_VIA, "Vias6" },
                                                                 { RECORD_TRACK, "Tracks6" },
                                                                 { RECORD_TEXT, "Texts6" },
                                                                 { RECORD_FILL, "Fills6" },
                                                                 { RECORD_REGION, "ShapeBasedRegions6" },
                                                                 { RECORD_POURED_REGION, "Regions6" } };

        for( const auto& [record, name] : kinds )
        {
            WRITER::RECORD_STREAM& stream = writer.Streams()[record];
            addStream( name, static_cast<uint32_t>( stream.count ), stream.bytes.Data() );
        }

        {
            // A board's table is an index, a length in bytes and the UTF-16 text with its terminator, for each string
            BYTES wide;

            for( size_t textIndex = 0; textIndex < writer.WideStrings().size(); textIndex++ )
            {
                std::vector<uint16_t> units;

                for( wxUniChar character : writer.WideStrings()[textIndex] )
                {
                    unsigned long code = character.GetValue();

                    if( code > 0xFFFF )
                    {
                        code -= 0x10000;
                        units.push_back( static_cast<uint16_t>( 0xD800 + ( code >> 10 ) ) );
                        units.push_back( static_cast<uint16_t>( 0xDC00 + ( code & 0x3FF ) ) );
                    }
                    else
                    {
                        units.push_back( static_cast<uint16_t>( code ) );
                    }
                }

                wide.U32( static_cast<uint32_t>( textIndex ) ).U32( static_cast<uint32_t>( ( units.size() + 1 ) * 2 ) );

                for( uint16_t unit : units )
                    wide.U16( unit );

                wide.U16( 0 );
            }

            addStream( "WideStrings6", static_cast<uint32_t>( writer.WideStrings().size() ), wide.Data() );
        }

        addStream( "Classes6", static_cast<uint32_t>( classCount ), classes.Data() );
        addStream( "Rules6", rules.Count(), rules.Data() );
        addStream( "Polygons6", static_cast<uint32_t>( polygonCount ), polygons.Data() );
        addStream( "Dimensions6", static_cast<uint32_t>( dimensionCount ), dimensions.Data() );
        addStream( "ComponentBodies6", static_cast<uint32_t>( modelBodies.m_bodyCount ), modelBodies.m_bodies.Data() );

        {
            addStream( "Models", static_cast<uint32_t>( modelBodies.m_models.size() ), modelBodies.ModelRecords() );

            for( size_t i = 0; i < modelBodies.m_models.size(); i++ )
                file.AddStream( "Models/" + std::to_string( i ), zlibCompressed( modelBodies.m_models[i].data ) );
        }

        // The streams a board has and this step does not fill, empty as Altium writes them when there is nothing
        for( const char* name : { "ModelsNoEmbed", "ExtendedPrimitiveInformation", "Connections6", "Coordinates6",
                                  "EmbeddedBoards6", "Embeddeds6", "FromTos6", "DifferentialPairs6", "SmartUnions",
                                  "Textures", "PinPairsSection", "PadViaLibraryLinks", "WaivedViolations" } )
        {
            addStream( name, 0, std::vector<uint8_t>() );
        }

        // Altium also keeps the 3D bodies as a shape based list with another vertex format; this writer leaves it
        // empty, as the older files that have only ComponentBodies6 do
        addStream( "ShapeBasedComponentBodies6", 0, std::vector<uint8_t>() );

        // The list of union names has one record, empty, in every board; with no record at all Altium reports "Stream
        // read error" in section UnionNames when it opens the file
        addStream( "UnionNames", 1, BYTES().U32( 0 ).Data() );
        addStream( "BoardRegions", boardRegionCount, boardRegion.Data() );

        for( const char* name : { "PadViaLibrary", "PadViaLibraryCache" } )
        {
            addStream( name, 0,
                       propertyBlock( "|PADVIALIBRARY.LIBRARYID={00000000-0000-0000-0000-000000000000}"
                                      "|PADVIALIBRARY.LIBRARYNAME=|PADVIALIBRARY.DISPLAYUNITS=1" ) );
        }

        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


void ALTIUM_PCBDOC_WRITER::Write( const wxString& aFilePath, BOARD& aBoard ) const
{
    std::vector<uint8_t> buffer = Serialize( aBoard );

    FILE* output = wxFopen( aFilePath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );

    size_t written = fwrite( buffer.data(), 1, buffer.size(), output );

    if( fclose( output ) != 0 || written != buffer.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );
}
