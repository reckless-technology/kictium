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

#include "altium_pcbdoc_writer.h"

#include "altium_pcblib_writer.h"
#include "altium_pcb_writing.h"
#include "altium_pcb_layer_plan.h"
#include "altium_pcb_primitive_writer.h"
#include "altium_pcb_regions.h"
#include "altium_pcb_custom_rules.h"
#include "altium_pcb_rule_records.h"
#include "altium_pcb_model_bodies.h"
#include "altium_pcb_losses.h"

#include <io/altium/altium_component_kind.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <netinfo.h>
#include <string_utils.h>
#include <footprint.h>
#include <io/altium/compound_file_writer.h>
#include <ki_exception.h>
#include <lseq.h>
#include <pcb_track.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <pcb_dimension.h>
#include <netclass.h>
#include <project/net_settings.h>
#include <component_classes/component_class.h>
#include <zone.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <layer_ids.h>
#include <math/vector2d.h>

#include <wx/string.h>


// ---------------------------------------------------------------------------------------------------------------
// The board: .PcbDoc
//
// The streams and the board, net and component records are written from what PCB_IO_ALTIUM_DESIGNER reads and from
// the public test boards of this repository; AltiumSharp was not consulted for them. The primitives are those of the
// primitive writer, altium_pcb_primitive_writer.cpp.
// ---------------------------------------------------------------------------------------------------------------


using namespace ALTIUM_PCB_WRITING;


namespace
{

/// The parameters of a component's part: the groups Altium writes, and their number
uint32_t addParameters( BYTES& aStream, const std::string& aUniqueId, uint16_t aIndex, const ALTIUM_PART_SOURCE& aPart )
{
    const std::string head = "|PRIMITIVEID=" + aUniqueId + "|ID=Component#" + std::to_string( aIndex );

    for( const char* appurtenance : { "Footprint", "System" } )
    {
        aStream.Raw(
                propertyBlock( head + "|APPURTENANCE=" + appurtenance + "|VARIANTGUID=" + appurtenance + "|COUNT=0" ) );
    }

    aStream.Raw( propertyBlock( head + "|VARIANTGUID=|COUNT=" + std::to_string( aPart.m_parameters.size() ) ) );

    // a line end is the one byte 10, as the schematic document has it
    const auto lineEnds = []( wxString aText )
    {
        aText.Replace( wxS( "\r\n" ), wxS( "\n" ) );
        aText.Replace( wxS( "\r" ), wxS( "\n" ) );
        return aText;
    };

    for( const auto& [name, value] : aPart.m_parameters )
    {
        bool        hasUnicode = false;
        std::string text = unicodeProperty( "NAME", lineEnds( name ), hasUnicode )
                           + unicodeProperty( "VALUE", lineEnds( value ), hasUnicode ) + "|ISIMPORTED=TRUE";

        if( hasUnicode )
            text = "|UNICODE=EXISTS" + text + "|UNICODE=EXISTS";

        aStream.Raw( propertyBlock( text ) );
    }

    return 3;
}


/// The margin a board shape generated for a board with no outline keeps around the items (#967)
constexpr int GENERATED_SHAPE_MARGIN = 2000000; // 2 mm, in nanometers


/// The box of everything a board holds, whatever its layer's visibility; empty for a board with nothing on it
BOX2I boxOfItems( const BOARD& aBoard )
{
    BOX2I box;

    for( const BOARD_ITEM* item : aBoard.Drawings() )
        box.Merge( item->GetBoundingBox() );

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
        box.Merge( footprint->GetBoundingBox( true ) );

    for( const PCB_TRACK* track : aBoard.Tracks() )
        box.Merge( track->GetBoundingBox() );

    for( const ZONE* zone : aBoard.Zones() )
        box.Merge( zone->GetBoundingBox() );

    return box;
}

/// The copper of tracks, vias and pads which is nearer an unplated hole than Altium's clearance rule lets it be, yet
/// no nearer than the board's hole clearance, which DRC reports here: the number of such pairs of an item and a hole,
/// and where the first hole is
std::pair<int, VECTOR2I> copperNearUnplatedHoles( const BOARD& aBoard )
{
    const BOARD_DESIGN_SETTINGS& settings = aBoard.GetDesignSettings();
    const int                    defaultClearance =
            settings.m_NetSettings->GetDefaultNetclass()->GetClearanceOpt().value_or( settings.m_MinClearance );

    std::vector<const PAD*>                  holes;
    std::vector<const BOARD_CONNECTED_ITEM*> connected( aBoard.Tracks().begin(), aBoard.Tracks().end() );

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( const PAD* pad : footprint->Pads() )
        {
            if( pad->GetAttribute() == PAD_ATTRIB::NPTH )
                holes.push_back( pad );
            else
                connected.push_back( pad );
        }
    }

    int      count = 0;
    VECTOR2I first;

    if( holes.empty() )
        return { count, first };

    // What a hole is compared with, worked out once for each item: the clearance of its net class and how far that
    // reaches from it
    struct COPPER
    {
        const BOARD_CONNECTED_ITEM* item;
        int                         clearance;
        BOX2I                       reach;
    };

    std::vector<COPPER> copper;
    copper.reserve( connected.size() );

    for( const BOARD_CONNECTED_ITEM* item : connected )
    {
        const NETCLASS* netclass = item->GetEffectiveNetClass();
        const int clearance = netclass ? netclass->GetClearanceOpt().value_or( defaultClearance ) : defaultClearance;
        BOX2I     reach = item->GetBoundingBox();
        reach.Inflate( clearance );
        copper.push_back( { item, clearance, reach } );
    }

    for( const PAD* hole : holes )
    {
        const std::shared_ptr<SHAPE> shape = hole->GetEffectiveHoleShape();
        const BOX2I                  box = shape->BBox();

        for( const auto& [item, clearance, reach] : copper )
        {
            if( !reach.Intersects( box ) )
                continue;

            int nearest = std::numeric_limits<int>::max();

            for( PCB_LAYER_ID layer : LSET( item->GetLayerSet() & LSET::AllCuMask() ).Seq() )
            {
                int actual = 0;

                if( item->GetEffectiveShape( layer )->Collide( shape.get(), clearance, &actual ) )
                    nearest = std::min( nearest, actual );
            }

            // The nanometer is for a distance rounded on the way
            if( nearest < clearance - 1 && nearest >= settings.m_HoleClearance - 1 && count++ == 0 )
                first = hole->GetPosition();
        }
    }

    return { count, first };
}

} // namespace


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

    // A board with no outline opens empty in Altium, whose view and grid follow the board shape and which keeps no
    // board where the shape is not: it is shifted as a board with an outline is, and given a shape, the box of its
    // items and a margin (#967)
    bool isShapeGenerated = false;

    if( boardEdges.GetWidth() == 0 && boardEdges.GetHeight() == 0 )
    {
        BOX2I items = boxOfItems( aBoard );

        if( items.GetWidth() > 0 || items.GetHeight() > 0 )
        {
            items.Inflate( GENERATED_SHAPE_MARGIN );
            boardEdges = items;
            isShapeGenerated = true;
        }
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
        collectLayers( *footprint, usedLayers, true ); // the designator and the comment

    for( const BOARD_ITEM* item : aBoard.Drawings() )
        usedLayers.insert( item->GetLayer() );

    usedLayers.erase( Edge_Cuts ); // the outline is the board's, not a layer of primitives

    LAYER_PLAN plan( usedLayers, userLayerPairs( aBoard ) );
    WRITER     writer( m_losses, plan );

    if( plan.UndeclaredPairs() > 0 )
        m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::LAYER_PAIR_NOT_DECLARED )] += plan.UndeclaredPairs();

    // The nets, by their place in the table
    std::map<int, int>    netIndex;
    std::vector<wxString> netNames;

    // A net's name is saved with some characters escaped ("{slash}"), which Altium would take as the name itself; the
    // schematic's export writes the plain name too. Should the plain name be another net's, this one keeps its own, as
    // Altium would join the two. Altium ignores case in net names, so the names are kept here in
    // capitals
    std::set<wxString> savedNames;
    std::set<wxString> writtenNames;
    std::set<wxString> linkedNames;

    for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
        savedNames.insert( net->GetNetname().Upper() );

    for( const auto& [net, written] : m_links.m_netNames )
        linkedNames.insert( UnescapeString( written ).Upper() );

    auto writtenName = [&]( const wxString& aSaved )
    {
        wxString name;

        // the schematic's export gave this one another name, which the board has to have too
        if( auto renamed = m_links.m_netNames.find( aSaved ); renamed != m_links.m_netNames.end() )
        {
            name = UnescapeString( renamed->second );
        }
        else
        {
            name = UnescapeString( aSaved );

            if( name != aSaved && ( savedNames.count( name.Upper() ) || writtenNames.count( name.Upper() ) ) )
                name = aSaved;
        }

        // two nets of a board whose names the schematic's export did not see, or did not know to differ
        if( writtenNames.count( name.Upper() ) )
        {
            wxString other;
            int      number = 2;

            do
            {
                other = wxString::Format( wxS( "%s_%d" ), name, number++ );
            } while( writtenNames.count( other.Upper() ) || savedNames.count( other.Upper() )
                     || linkedNames.count( other.Upper() ) );

            m_losses[wxString::Format( wxS( "net %s (written as %s: Altium ignores case in net names, and would join "
                                            "it with another net)" ),
                                       UnescapeString( aSaved ), other )]++;
            name = other;
        }

        writtenNames.insert( name.Upper() );
        return name;
    };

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
            m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::NET_BEYOND_FILE_LIMIT )]++;
            continue;
        }

        netIndex[net->GetNetCode()] = static_cast<int>( netNames.size() );
        netNames.push_back( writtenName( net->GetNetname() ) );
    }

    writer.SetBoardMode( netIndex );

    // The components, and what they own
    BYTES components;
    int   componentCount = 0;

    std::vector<std::pair<const FOOTPRINT*, uint16_t>> componentFootprints;

    // The parameters of the components the schematic has: three groups for each, as Altium writes them
    BYTES    parameters;
    uint32_t parameterGroups = 0;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( componentCount >= 0xFFFE )
        {
            m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::FOOTPRINT_BEYOND_FILE_LIMIT )]++;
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
        // Shown only where its text is written: Altium makes one of its own for a component that says it shows one
        auto isShown = [&]( const PCB_FIELD& aField )
        {
            return aField.IsVisible() && writer.isFieldWritten( aField ) ? "TRUE" : "FALSE";
        };

        properties += std::string( "|NAMEON=" ) + isShown( footprint->Reference() );
        properties += std::string( "|COMMENTON=" ) + isShown( footprint->Value() );
        properties += "|GROUPNUM=0|COUNT=0|ROTATION=" + degreesText( footprint->GetOrientationDegrees() );
        properties += "|HEIGHT=" + milText( footprint->GetHeight() );
        properties += textProperty( "SOURCEDESIGNATOR", footprint->GetReference() );

        // The part's kind is the schematic's, which Altium compares, and the footprint's own where there is none
        int kind = ALTIUM_COMPONENT_KIND::Of( footprint->IsNetTie()
                                                      || footprint->GetKeywords().Lower().Contains( wxS( "net tie" ) ),
                                              false, footprint->IsExcludedFromBOM() );

        // A footprint with no path is a part of the board only, and one the schematic does not have is said to be
        if( !footprint->GetPath().empty() && !m_links.m_parts.empty() )
        {
            if( auto part = m_links.m_parts.find( footprint->GetPath().AsString() ); part != m_links.m_parts.end() )
            {
                properties += textProperty( "SOURCEUNIQUEID", part->second );

                // Altium compares what the schematic's component and the board's say of the part
                if( auto source = m_links.m_sources.find( part->second ); source != m_links.m_sources.end() )
                {
                    const ALTIUM_PART_SOURCE& said = source->second;
                    const std::string         uniqueId =
                            uniqueIdText( "component" + std::string( footprint->m_Uuid.AsString().utf8_str() ) );

                    if( !said.m_library.IsEmpty() )
                        properties += textProperty( "SOURCECOMPONENTLIBRARY", said.m_library );

                    properties += textProperty( "SOURCELIBREFERENCE", said.m_symbol );
                    kind = said.m_componentKind;

                    if( !said.m_description.IsEmpty() )
                        properties += textProperty( "SOURCEDESCRIPTION", said.m_description );

                    properties += "|UNIQUEID=" + uniqueId;
                    parameterGroups += addParameters( parameters, uniqueId, index, said );
                }
            }
            else
                m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::FOOTPRINT_NOT_IN_SCHEMATIC )]++;
        }

        for( const auto& [field, value] : ALTIUM_COMPONENT_KIND::Fields( kind ) )
            properties += "|" + std::string( wxString( field ).Upper().utf8_str() ) + "=" + std::to_string( value );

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
                writer.loss( ALTIUM_PCB_LOSS::TRACK_ON_UNMAPPED_LAYER );
            else
                writer.writeArcShape( SHAPE_ARC( arc->GetStart(), arc->GetMid(), arc->GetEnd(), arc->GetWidth() ),
                                      arc->GetWidth(), layer );

            break;
        }

        default:
        {
            const int layer = plan.Altium( track->GetLayer() );

            if( layer == 0 )
                writer.loss( ALTIUM_PCB_LOSS::TRACK_ON_UNMAPPED_LAYER );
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

            if( text->GetText().IsEmpty() )
                continue; // nothing to lose
            else if( !text->IsVisible() )
                writer.loss( ALTIUM_PCB_LOSS::HIDDEN_TEXT );
            else if( layer == 0 )
                writer.loss( ALTIUM_PCB_LOSS::TEXT_ON_UNMAPPED_LAYER );
            else
                writer.writeText( *text, *text, layer, false, false );
        }
        else if( item->Type() == PCB_TEXTBOX_T )
        {
            const PCB_TEXTBOX* box = static_cast<const PCB_TEXTBOX*>( item );
            const int          layer = plan.Altium( box->GetLayer() );

            if( layer == 0 )
                writer.loss( ALTIUM_PCB_LOSS::TEXT_ON_UNMAPPED_LAYER );
            else
                writer.writeTextBox( *box, layer );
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
                writer.loss( ALTIUM_PCB_LOSS::DIMENSION_ON_UNMAPPED_LAYER );
            }
            else
            {
                dimensions.Raw( record );
                dimensionCount++;
            }
        }
        else if( item->Type() == PCB_DIM_ORTHOGONAL_T || item->Type() == PCB_DIM_LEADER_T )
        {
            writer.loss( ALTIUM_PCB_LOSS::ORTHOGONAL_OR_LEADER_DIMENSION );
        }
        else
        {
            writer.loss( ALTIUM_PCB_LOSS::BOARD_GRAPHIC_ITEM_UNSUPPORTED );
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

    // Every keep-out of the board's Keep-Out layer, and every unplated hole, which Altium's clearance rule holds
    // against the pours: a pour is held to the rule of polygons where there is one, the rule of everything otherwise.
    // KiCad's fills reach a rule area, which it holds to no clearance, and come as near an unplated hole with no copper
    // around it as the board's hole clearance, so each fill is drawn back from these by that clearance.  A rule area
    // written as a copper region which keeps out the pour is held the same way, on its own layers only
    SHAPE_POLY_SET                         pourKeepOuts;
    std::map<PCB_LAYER_ID, SHAPE_POLY_SET> regionKeepOuts;
    {
        std::shared_ptr<NETCLASS> defaultClass = aBoard.GetDesignSettings().m_NetSettings->GetDefaultNetclass();
        const int                 pourKeepOutClearance =
                zoneClearance > 0
                        ? zoneClearance
                        : defaultClass->GetClearanceOpt().value_or( aBoard.GetDesignSettings().m_MinClearance );

        auto addKeepOut = [&]( const ZONE* aZone )
        {
            if( !aZone->GetIsRuleArea() )
                return;

            const bool isOnEveryLayer = isKeepOutLayerArea( *aZone );

            if( !isOnEveryLayer && !isCopperRegionKeepingPourOut( *aZone ) )
                return;

            SHAPE_POLY_SET outline = aZone->GetBoardOutline();
            outline.Unfracture();

            if( isOnEveryLayer )
            {
                pourKeepOuts.Append( outline );
                return;
            }

            for( PCB_LAYER_ID layer : LSET( aZone->GetLayerSet() & LSET::AllCuMask() ).Seq() )
                regionKeepOuts[layer].Append( outline );
        };

        for( const ZONE* zone : aBoard.Zones() )
            addKeepOut( zone );

        for( const FOOTPRINT* footprint : aBoard.Footprints() )
        {
            for( const ZONE* zone : footprint->Zones() )
                addKeepOut( zone );

            for( const PAD* pad : footprint->Pads() )
            {
                if( pad->GetAttribute() == PAD_ATTRIB::NPTH )
                    pad->TransformHoleToPolygon( pourKeepOuts, 0, KEEP_OUT_ARC_ERROR, ERROR_OUTSIDE );
            }
        }

        auto drawOut = [&]( SHAPE_POLY_SET& aKeepOuts )
        {
            aKeepOuts.Simplify();
            aKeepOuts.Inflate( pourKeepOutClearance + POUR_RETREAT + KEEP_OUT_ARC_ERROR,
                               CORNER_STRATEGY::ROUND_ALL_CORNERS, KEEP_OUT_ARC_ERROR );
        };

        drawOut( pourKeepOuts );

        for( auto& [layer, keepOuts] : regionKeepOuts )
            drawOut( keepOuts );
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
        m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::ZONE_PRIORITIES )]++;

    // The pours are drawn back above; the rest is the design's, and is only named
    if( const auto [count, first] = copperNearUnplatedHoles( aBoard ); count > 0 )
    {
        wxString reason = AltiumPcbLossText( ALTIUM_PCB_LOSS::COPPER_NEAR_UNPLATED_HOLE );
        reason << wxString::Format( wxS( " (first at the hole at %.3f, %.3f mm)" ), // format:allow
                                    first.x / 1e6, first.y / 1e6 );
        m_losses[reason] += count;
    }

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
            writer.loss( ALTIUM_PCB_LOSS::ZONE_ON_NO_COPPER_LAYER );
            continue;
        }

        if( zone->IsTeardropArea() )
        {
            writer.loss( ALTIUM_PCB_LOSS::TEARDROP_ZONE );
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
            writer.loss( ALTIUM_PCB_LOSS::ZONE_RELIEF_ONLY_FOR_THROUGH_HOLE_PADS );

        style.gap = zone->GetThermalReliefGap();
        style.spoke = zone->GetThermalReliefSpokeWidth();
        zoneSettings.emplace_back( style, zone->GetLocalClearance() );

        // What a polygon holds of them: dead copper removal (islands "always") and the narrowest neck (the zone's
        // minimum width); not the corner style, nor removal of islands below an area
        writer.loss( ALTIUM_PCB_LOSS::ZONE_CORNERS_AND_ISLAND_REMOVAL );

        const bool isHatched = zone->GetFillMode() == ZONE_FILL_MODE::HATCH_PATTERN;

        if( isHatched )
        {
            const double degrees = std::fmod( std::abs( zone->GetHatchOrientation().AsDegrees() ), 90.0 );

            if( degrees > 0.001 && std::abs( degrees - 45.0 ) > 0.001 )
                writer.loss( ALTIUM_PCB_LOSS::HATCH_ORIENTATION_UNSUPPORTED );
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
                    writer.loss( ALTIUM_PCB_LOSS::POLYGON_BEYOND_FILE_LIMIT );
                    continue;
                }

                const uint16_t    polygon = static_cast<uint16_t>( polygonCount++ );
                const uint16_t    net = writer.NetOf( zone->GetNetCode() );
                const std::string layerName = altiumLayerName( altiumLayer );

                // A polygon of no net has no NET field. The binary records' 65535 is taken for a net here, and Altium
                // does not open the board
                const std::string netField = net == ALTIUM_NET_UNCONNECTED ? "" : "|NET=" + std::to_string( net );

                // Copper of no net is all dead to Altium, so it must not remove it: KiCad's filler keeps a fill whose
                // every outline is an island
                const bool isRemovingDead =
                        net != ALTIUM_NET_UNCONNECTED && zone->GetIslandRemovalMode() == ISLAND_REMOVAL_MODE::ALWAYS;

                std::string properties =
                        "|SELECTION=FALSE|LAYER=" + layerName + "|LAYER_V7=" + layerName + std::string( "|LOCKED=" )
                        + ( zone->IsLocked() ? "TRUE" : "FALSE" )
                        + "|POLYGONOUTLINE=FALSE|USERROUTED=TRUE|KEEPOUT=FALSE|UNIONINDEX=0" + netField
                        + "|POLYGONTYPE=Polygon|POURINDEX="
                        + std::to_string( highestPriority - zone->GetAssignedPriority() )
                        + "|REMOVEDEAD=" + ( isRemovingDead ? "TRUE" : "FALSE" )
                        + "|REMOVENECKS=TRUE|NECKWIDTHTHRESHOLD=" + milText( zone->GetMinThickness() )
                        + "|USEOCTAGONS=FALSE|MINPRIMLENGTH=3.0000mil"
                          "|AVOIDOBSTACLES=TRUE|POUROVER=TRUE|POUROVERSTYLE=1"; // over all of its own net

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

                properties += vertexProperties( closedOutlineVertices( outline ) );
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

                    if( auto found = regionKeepOuts.find( layer ); found != regionKeepOuts.end() )
                        fill.BooleanSubtract( found->second );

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
        m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::GROUP )] += static_cast<int>( aBoard.Groups().size() );

    // The outline, and the cutouts inside it
    SHAPE_POLY_SET              outlines;
    std::vector<OUTLINE_VERTEX> boardVertices;

    BYTES    boardRegion;
    uint32_t boardRegionCount = 0;

    if( isShapeGenerated )
    {
        SHAPE_LINE_CHAIN rectangle;
        rectangle.Append( boardEdges.GetLeft(), boardEdges.GetTop() );
        rectangle.Append( boardEdges.GetRight(), boardEdges.GetTop() );
        rectangle.Append( boardEdges.GetRight(), boardEdges.GetBottom() );
        rectangle.Append( boardEdges.GetLeft(), boardEdges.GetBottom() );
        rectangle.SetClosed( true );

        boardVertices = closedOutlineVertices( rectangle );
        m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::BOARD_SHAPE_GENERATED )]++;
    }
    else if( aBoard.GetBoardPolygonOutlines( outlines, false, nullptr, true ) && outlines.OutlineCount() > 0 )
    {
        boardVertices = closedOutlineVertices( outlines.COutline( 0 ) );

        if( outlines.OutlineCount() > 1 )
            m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::BOARD_OUTLINE_BEYOND_FIRST )] += outlines.OutlineCount() - 1;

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
        time_t    now = m_date.value_or( time( nullptr ) );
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
    board += plan.LayerTable( copperCount, &stack );
    board += layerStack.Sets( false );

    board += vertexProperties( boardVertices );

    // The net classes, and the component classes
    BYTES classes;
    int   classCount = 0;

    BOARD_DESIGN_SETTINGS&        settings = aBoard.GetDesignSettings();
    std::shared_ptr<NET_SETTINGS> netSettings = settings.m_NetSettings;

    std::vector<std::pair<std::string, std::shared_ptr<NETCLASS>>> namedClasses; // the classes with rules of their own
    std::set<wxString>                                             componentClassNames;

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
                    record.members.push_back( netNames[netIndex.at( net->GetNetCode() )] );
            }

            classes.Raw( classRecord( record ) );
            classCount++;

            if( name.Contains( wxS( "'" ) ) )
                m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::NET_CLASS_NAME_WITH_APOSTROPHE )]++;
            else
                namedClasses.emplace_back( std::string( name.utf8_str() ), netclass );

            if( netclass->HasDiffPairWidth() || netclass->HasDiffPairGap() || netclass->HasDiffPairViaGap() )
                m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::NET_CLASS_DIFFERENTIAL_PAIR_SIZES )]++;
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

        for( const auto& [name, members] : componentClasses )
            componentClassNames.insert( name );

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

    // The design rules: what the reader turns back into the board's minimums and net classes
    RULE_RECORDS rules;

    std::set<std::tuple<std::string, std::string, std::string>> customScopes;

    {
        std::shared_ptr<NETCLASS> defaultClass = netSettings->GetDefaultNetclass();

        const int clearance = defaultClass->GetClearanceOpt().value_or( settings.m_MinClearance );
        const int trackWidth = defaultClass->GetTrackWidthOpt().value_or( settings.m_TrackMinWidth );
        const int viaDiameter = defaultClass->GetViaDiameterOpt().value_or( settings.m_ViasMinSize );
        const int viaDrill = defaultClass->GetViaDrillOpt().value_or( settings.m_MinThroughDrill );

        // The reader sets the board's smallest clearance from the clearance of everything, as it does the default
        // class's
        if( clearance != settings.m_MinClearance )
            m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::BOARD_MINIMUM_CLEARANCE_DIFFERS )]++;

        auto scopeOf = []( const std::string& aName )
        {
            return "InNetClass('" + aName + "')";
        };

        auto clearanceProperties = []( int aGap )
        {
            return "|GAP=" + milText( aGap ) + "|GENERICCLEARANCE=" + milText( aGap )
                   + "|IGNOREPADTOPADCLEARANCEINFOOTPRINT=FALSE|OBJECTCLEARANCES=";
        };

        // KiCad's clearance to the edge is the clearance of copper to it: pads, vias and the tracks, arcs, regions and
        // fills on the copper layers; silkscreen, courtyards and the like may touch the edge
        std::string copperScope;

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

            copperScope = "(IsPad Or IsVia Or ((IsTrack Or IsArc Or IsRegion Or IsFill) And (" + onCopper + ")))";
        }

        // The board's custom rules come first, so that they win, and the general rules and net classes after them
        {
            CUSTOM_RULE_CONTEXT context;
            context.trackMinimum = settings.m_TrackMinWidth;
            context.trackWidth = trackWidth;
            context.viaMinimum = settings.m_ViasMinSize;
            context.viaDiameter = viaDiameter;
            context.drillMinimum = settings.m_MinThroughDrill;
            context.viaDrill = viaDrill;
            context.copperScope = copperScope;
            context.thermalGap = settings.GetDefaultZoneSettings().m_ThermalReliefGap;
            context.spokeWidth = settings.GetDefaultZoneSettings().m_ThermalReliefSpokeWidth;
            context.otherClearances = { clearance };

            if( zoneClearance > 0 )
                context.otherClearances.push_back( zoneClearance );

            for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
            {
                if( auto found = netIndex.find( net->GetNetCode() ); found != netIndex.end() && found->second >= 0 )
                    context.nets[net->GetNetname().Lower()] = netNames[found->second];
            }

            for( const auto& [name, netclass] : namedClasses )
            {
                const wxString text = wxString::FromUTF8( name );
                context.netClasses[text.Lower()] = text;

                if( netclass->HasClearance() )
                    context.otherClearances.push_back( netclass->GetClearance() );
            }

            for( const auto& [footprint, index] : componentFootprints )
            {
                const LIB_ID&    id = footprint->GetFPID();
                const wxString   name = id.GetLibItemName().wx_str();
                FOOTPRINT_NAMES& names = context.footprints[name.Lower()];
                names.name = name;
                names.libraries.insert( id.GetLibNickname().wx_str() );
            }

            for( const wxString& className : componentClassNames )
                context.componentClasses[className.Lower()] = className;

            const LSEQ copper = aBoard.GetEnabledLayers().CuStack();

            for( size_t i = 0; i < copper.size() && i < copperNumbers.size(); i++ )
            {
                auto              found = stack.find( copperNumbers[i] );
                const std::string name = found != stack.end() && !found->second.name.empty()
                                                 ? found->second.name
                                                 : defaultLayerName( copperNumbers[i] );

                context.copperLayers[LSET::Name( copper[i] ).Lower()] = wxString::FromUTF8( name );
                context.copperLayers[aBoard.GetLayerName( copper[i] ).Lower()] = wxString::FromUTF8( name );
            }

            const CUSTOM_RULES custom = customRules( aBoard, context );

            for( const auto& [reason, count] : custom.losses )
                m_losses[reason] += count;

            for( const CLASS_RECORD& padClass : custom.padClasses )
            {
                classes.Raw( classRecord( padClass ) );
                classCount++;
            }

            for( const CUSTOM_RECORD& record : custom.records )
            {
                rules.Add( record.kind, record.scope1, record.extra, record.netScope, true, record.scope2 );

                // A rule of one net's own pairs takes the place of no general rule
                if( record.netScope != "SameNet" )
                    customScopes.insert( { record.kind, record.scope1, record.scope2 } );
            }
        }

        // A general rule of the same scopes as a custom one could never apply, so it is not written a second time
        auto addGeneral = [&]( const std::string& aKind, const std::string& aScope, const std::string& aExtra,
                               const std::string& aNetScope = "AnyNet", bool aIsEnabled = true )
        {
            if( customScopes.count( { aKind, aScope, "All" } ) == 0 )
                rules.Add( aKind, aScope, aExtra, aNetScope, aIsEnabled );
        };

        // Altium adds its default rule of a kind only to a file with none of that kind, so beside a custom rule each kind
        // needs a rule for everything else.  Those the board's settings give are written anyway; these are not
        auto hasCustom = [&]( const std::string& aKind )
        {
            auto found = customScopes.lower_bound( { aKind, "", "" } );
            return found != customScopes.end() && std::get<0>( *found ) == aKind;
        };

        if( hasCustom( "ShortCircuit" ) )
            addGeneral( "ShortCircuit", "All", "|ALLOWED=FALSE", "DifferentNets" );

        // Altium has no default of this kind: a board without the rule has no ring checked.  One for every object takes
        // its place
        if( settings.m_ViasMinAnnularWidth > 0 && customScopes.count( { "MinimumAnnularRing", "All", "All" } ) == 0 )
        {
            addGeneral( "MinimumAnnularRing", PLATED_SCOPE,
                        "|MINIMUMRING=" + milText( settings.m_ViasMinAnnularWidth ) );
        }

        for( const auto& [name, netclass] : namedClasses )
        {
            if( netclass->HasClearance() )
                addGeneral( "Clearance", scopeOf( name ), clearanceProperties( netclass->GetClearance() ),
                            "DifferentNets" );
        }

        // The clearance of a polygon is the one rule that names polygons: the most common of the zones' own, voted
        // above
        if( zoneClearance > 0 )
            addGeneral( "Clearance", "InPolygon", clearanceProperties( zoneClearance ), "DifferentNets" );

        addGeneral( "Clearance", "All", clearanceProperties( clearance ), "DifferentNets" );

        auto widthProperties = [&]( int aMinimum, int aPreferred )
        {
            return "|MAXLIMIT=" + milText( std::max( aPreferred, NO_LIMIT ) )
                   + "|MINLIMIT=" + minimumWidthText( aMinimum ) + "|PREFEREDWIDTH=" + milText( aPreferred );
        };

        for( const auto& [name, netclass] : namedClasses )
        {
            if( netclass->HasTrackWidth() )
            {
                addGeneral( "Width", scopeOf( name ),
                            widthProperties( std::min( netclass->GetTrackWidth(), settings.m_TrackMinWidth ),
                                             netclass->GetTrackWidth() ) );
            }
        }

        addGeneral( "Width", "All", widthProperties( settings.m_TrackMinWidth, trackWidth ) );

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

                addGeneral( "RoutingVias", scopeOf( name ),
                            viaProperties( diameter, drill, std::min( diameter, settings.m_ViasMinSize ),
                                           std::min( drill, settings.m_MinThroughDrill ) ) );
            }
        }

        addGeneral( "RoutingVias", "All",
                    viaProperties( viaDiameter, viaDrill, settings.m_ViasMinSize, settings.m_MinThroughDrill ) );

        addGeneral( "HoleSize", "All",
                    "|ABSOLUTEVALUES=TRUE|MAXLIMIT=" + milText( NO_LIMIT ) + "|MINLIMIT="
                            + milText( settings.m_MinThroughDrill ) + "|MAXPERCENT=80.000|MINPERCENT=20.000" );
        addGeneral( "HoleToHoleClearance", "All",
                    "|GAP=" + milText( settings.m_HoleToHoleMin ) + "|ALLOWSTACKEDMICROVIAS=TRUE" );

        // The checks the designs this was compared with switch off, which Altium switches on again when it fills in
        // the rules a file lacks: KiCad has no counterpart of any of the three.  Beside a custom courtyard rule the
        // courtyards of every other part may still not overlap, as DRC holds them; they may not touch either
        addGeneral( "SilkToSilkClearance", "All", "|SILKTOSILKCLEARANCE=10mil", "AnyNet", false );
        addGeneral( "SilkToSolderMaskClearance", "IsPad", "|MINSILKSCREENTOMASKGAP=10mil|CLEARANCETOEXPOSEDCOPPER=TRUE",
                    "AnyNet", false );
        const bool        hasCourtyardRule = hasCustom( "ComponentClearance" );
        const std::string courtyardGap = hasCourtyardRule ? TOUCHING_COURTYARD_GAP : "10mil";
        addGeneral( "ComponentClearance", "All",
                    "|GAP=" + courtyardGap + "|COLLISIONCHECKMODE=3|VERTICALGAP=" + courtyardGap
                            + "|SHOWDISTANCES=FALSE",
                    "DifferentNets", hasCourtyardRule );
        if( customScopes.count( { "BoardOutlineClearance", "All", "All" } ) == 0 )
        {
            addGeneral( "BoardOutlineClearance", copperScope,
                        outlineClearanceProperties( settings.m_CopperEdgeClearance ), "DifferentNets" );
        }

        // Altium switches this check on when a file has no rule; KiCad's own minimum is what the board keeps
        addGeneral( "MinimumSolderMaskSliver", "All",
                    "|MINSOLDERMASKWIDTH=" + milText( settings.m_SolderMaskMinWidth ) );
        addGeneral( "SolderMaskExpansion", "All",
                    "|EXPANSION=" + milText( settings.m_SolderMaskExpansion ) + "|ISTENTINGTOP=FALSE" );
        addGeneral( "PasteMaskExpansion", "All", "|EXPANSION=" + milText( settings.m_SolderPasteMargin ) );

        if( settings.m_SolderPasteMarginRatio != 0.0 )
            m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::SOLDER_PASTE_MARGIN_RATIO )]++;

        static const char* const styles[3] = { "Direct", "Relief", "NoConnect" };

        auto addPolygonConnect = [&]( const CONNECTION_STYLE& aStyle )
        {
            addGeneral( "PolygonConnect", "All",
                        std::string( "|CONNECTSTYLE=" ) + styles[aStyle.connect]
                                + "|RELIEFCONDUCTORWIDTH=" + milText( aStyle.spoke )
                                + "|RELIEFENTRIES=4|POLYGONRELIEFANGLE=90 Angle|AIRGAPWIDTH=" + milText( aStyle.gap ) );
        };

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
                    m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::ZONE_PAD_CONNECTION_DIFFERS )]++;
                }

                if( localClearance && *localClearance > 0 && *localClearance != zoneClearance )
                    m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::ZONE_CLEARANCE_DIFFERS )]++;

                if( !localClearance || *localClearance <= 0 )
                    m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::ZONE_WITHOUT_OWN_CLEARANCE )]++;
            }

            addPolygonConnect( common );
            addGeneral( "PlaneClearance", "All", "|CLEARANCE=" + milText( clearance ) );
        }
        else if( hasCustom( "PolygonConnect" ) )
        {
            // No polygon says how the board connects its pads: the settings a new zone takes do
            const ZONE_SETTINGS& zoneDefaults = settings.GetDefaultZoneSettings();
            CONNECTION_STYLE     style;

            switch( zoneDefaults.GetPadConnection() )
            {
            case ZONE_CONNECTION::FULL: style.connect = 0; break;
            case ZONE_CONNECTION::NONE: style.connect = 2; break;
            default: style.connect = 1; break;
            }

            style.gap = zoneDefaults.m_ThermalReliefGap;
            style.spoke = zoneDefaults.m_ThermalReliefSpokeWidth;
            addPolygonConnect( style );
        }
    }

    // The 3D models, a linked one's file embedded, and the bodies that place them on their components
    MODEL_BODIES modelBodies( aBoard.GetProject() );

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

        // The seed of the board's identifiers
        const std::string boardSeed =
                "board" + std::to_string( netNames.size() ) + "/" + std::to_string( componentCount );

        {
            BYTES             header;
            const std::string title = "PCB 6.0 Binary File";
            const std::string guid = guidText( boardSeed );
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

        if( parameterGroups > 0 )
            addStream( "PrimitiveParameters", parameterGroups, parameters.Data() );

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
                file.AddStream( "Models/" + std::to_string( i ), zlibCompress( modelBodies.m_models[i].data ) );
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

        // The pad and via library and its cache: Altium names each <Local> and gives each a GUID of its own
        for( const char* name : { "PadViaLibrary", "PadViaLibraryCache" } )
        {
            addStream( name, 0,
                       propertyBlock( "|PADVIALIBRARY.LIBRARYID=" + guidText( boardSeed + "/" + name )
                                      + "|PADVIALIBRARY.LIBRARYNAME=<Local>|PADVIALIBRARY.DISPLAYUNITS=1" ) );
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
