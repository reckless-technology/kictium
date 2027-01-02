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

/**
 * @file test_altium_pcbdoc_writer.cpp
 *
 * Boards written with ALTIUM_PCBDOC_WRITER and read back with PCB_IO_ALTIUM_DESIGNER.
 *
 * Each board is read, written, and read again, and the two reads are compared: the nets, which pad is on which net
 * (the connectivity), where each footprint sits, the tracks, arcs and vias with their nets, the copper layers and the
 * outline. Nothing here opens the file in Altium Designer: that the importer reads back what the writer wrote shows
 * the writer and the reader agree, not that Altium agrees with either.
 *
 * KICTIUM_PCBDOC_ROUNDTRIP_DIR names a directory of boards to run the same over; what is printed for it is counts,
 * never the name or content of a board.
 */

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/latin1_locale.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/altium_export.h>
#include <pcb/pcb_io/altium/altium_design_rules.h>
#include <pcb/pcb_io/altium/altium_parser_pcb.h>
#include <pcb/pcb_io/altium/altium_pcb_compound_file.h>
#include <common/io/altium/altium_parser_utils.h>
#include <pcb/pcb_io/altium/altium_pcb_losses.h>
#include <pcb/pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>

#include "altium_authored_reference.h"

#include <random>

#include <board.h>
#include <board_design_settings.h>
#include <component_classes/component_class.h>
#include <component_classes/component_class_manager.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_condition.h>
#include <drc/drc_rule_parser.h>
#include <footprint.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_compound.h>
#include <geometry/shape_poly_set.h>
#include <geometry/shape_segment.h>
#include <compoundfilereader.h>
#include <embedded_files.h>
#include <io/altium/altium_design_links.h>
#include <io/altium/altium_props_utils.h>
#include <io/altium/altium_writer_primitives.h>
#include <ki_exception.h>
#include <layer_ids.h>
#include <lseq.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_dimension.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_3d_body.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <pcb_track.h>
#include <project.h>
#include <project/net_settings.h>
#include <settings/settings_manager.h>
#include <zone.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <sstream>


namespace
{

/// Everything is compared to this many nanometers: the file keeps a tenth of a micro-inch, and the reader rounds to 10 nm
constexpr int LENGTH_TOLERANCE = 20;

constexpr int MM = 1000000;


/// What a comparison of two boards found, by kind, so a run over many boards reports counts and never names
struct BOARD_COMPARISON
{
    int                        m_boards = 0;
    int                        m_nets = 0;
    int                        m_footprints = 0;
    int                        m_pads = 0;
    int                        m_padNetPairs = 0;
    int                        m_tracks = 0;
    int                        m_arcs = 0;
    int                        m_vias = 0;
    int                        m_zones = 0;
    int                        m_netClasses = 0;
    int                        m_settings = 0;
    int                        m_models = 0;
    int                        m_dimensions = 0;
    int                        m_boardsWithEqualConnectivity = 0;
    int                        m_boardsWithNoDifference = 0;
    std::map<std::string, int> m_differences;

    void Differ( const std::string& aKind, int aCount = 1 ) { m_differences[aKind] += aCount; }

    int DifferenceCount() const
    {
        int count = 0;

        for( const auto& [kind, number] : m_differences )
            count += number;

        return count;
    }

    void Add( const BOARD_COMPARISON& aOther )
    {
        m_boards += aOther.m_boards;
        m_nets += aOther.m_nets;
        m_footprints += aOther.m_footprints;
        m_pads += aOther.m_pads;
        m_padNetPairs += aOther.m_padNetPairs;
        m_tracks += aOther.m_tracks;
        m_arcs += aOther.m_arcs;
        m_vias += aOther.m_vias;
        m_zones += aOther.m_zones;
        m_netClasses += aOther.m_netClasses;
        m_settings += aOther.m_settings;
        m_models += aOther.m_models;
        m_dimensions += aOther.m_dimensions;
        m_boardsWithEqualConnectivity += aOther.m_boardsWithEqualConnectivity;
        m_boardsWithNoDifference += aOther.m_boardsWithNoDifference;

        for( const auto& [kind, number] : aOther.m_differences )
            m_differences[kind] += number;
    }
};


/// A thing with a place in a bucket and numbers that must agree to within a tolerance
struct MEASURED
{
    std::string         m_bucket;
    std::vector<double> m_values;
};


/// How many of \a aBefore have no partner in \a aAfter, and how many of \a aAfter have none in \a aBefore
std::pair<int, int> unmatched( const std::vector<MEASURED>& aBefore, const std::vector<MEASURED>& aAfter,
                               double aTolerance, double aRelativeTolerance = 0.0 )
{
    std::map<std::string, std::vector<const MEASURED*>> pool;

    for( const MEASURED& item : aAfter )
        pool[item.m_bucket].push_back( &item );

    int missing = 0;

    for( const MEASURED& item : aBefore )
    {
        std::vector<const MEASURED*>& candidates = pool[item.m_bucket];
        bool                          isFound = false;

        for( size_t i = 0; i < candidates.size() && !isFound; i++ )
        {
            const MEASURED& other = *candidates[i];
            bool            isSame = other.m_values.size() == item.m_values.size();

            for( size_t k = 0; isSame && k < item.m_values.size(); k++ )
                isSame = std::abs( item.m_values[k] - other.m_values[k] )
                         <= aTolerance
                                    + aRelativeTolerance
                                              * std::max( std::abs( item.m_values[k] ), std::abs( other.m_values[k] ) );

            if( isSame )
            {
                candidates.erase( candidates.begin() + i );
                isFound = true;
            }
        }

        if( !isFound )
        {
            missing++;

            if( std::getenv( "KICTIUM_PCBDOC_DEBUG" ) )
            {
                std::cout << "      no partner: " << item.m_bucket;

                for( double value : item.m_values )
                    std::cout << " " << value;

                std::cout << std::endl;
            }
        }
    }

    int extra = 0;

    for( const auto& [bucket, rest] : pool )
    {
        extra += static_cast<int>( rest.size() );

        if( std::getenv( "KICTIUM_PCBDOC_DEBUG" ) )
        {
            for( const MEASURED* item : rest )
            {
                std::cout << "      extra: " << item->m_bucket;

                for( double value : item->m_values )
                    std::cout << " " << value;

                std::cout << std::endl;
            }
        }
    }

    return { missing, extra };
}


double normalizedDegrees( double aDegrees )
{
    double degrees = std::fmod( aDegrees, 360.0 );

    if( degrees < 0 )
        degrees += 360.0;

    // 359.9999 and 0 are the same direction
    return degrees > 359.9995 ? 0.0 : degrees;
}


/// Measure what the writer is meant to keep of a board
struct BOARD_FACTS
{
    std::set<std::string>    m_nets;
    std::vector<MEASURED>    m_footprints;
    std::vector<MEASURED>    m_pads;
    std::vector<MEASURED>    m_padNets; ///< reference, pad number and net, with no number to compare
    std::vector<MEASURED>    m_tracks;
    std::vector<MEASURED>    m_arcs;
    std::vector<MEASURED>    m_vias;
    std::vector<MEASURED>    m_zones;      ///< a zone on a layer: its net, layer, priority and outline, and its rules
    std::vector<MEASURED>    m_zoneAreas;  ///< its outline and its poured copper, in square millimeters
    std::vector<MEASURED>    m_netClasses; ///< each class with the values it sets, and each net with its class
    std::vector<MEASURED>    m_settings; ///< the board's smallest sizes and clearances and what the rules say of masks
    std::vector<MEASURED>    m_models;
    std::vector<MEASURED>    m_dimensions;
    std::vector<std::string> m_copperNames;
    int                      m_copperCount = 0;
    double                   m_outlineArea = 0;
    int                      m_outlineCount = 0;
    int                      m_holeCount = 0;
    BOX2I                    m_edges;
};


std::string netName( const BOARD_CONNECTED_ITEM& aItem )
{
    return std::string( aItem.GetNetname().utf8_str() );
}


BOARD_FACTS measure( BOARD& aBoard )
{
    BOARD_FACTS facts;

    // The reader puts a board in the middle of its page by its outline; a board is measured from its own outline,
    // whose corner does not depend on how thick the edge lines are drawn
    SHAPE_POLY_SET outlines;
    const bool     hasOutline = aBoard.GetBoardPolygonOutlines( outlines, false );

    facts.m_edges =
            hasOutline && outlines.OutlineCount() > 0 ? BOX2I( outlines.BBox() ) : aBoard.GetBoardEdgesBoundingBox();
    const VECTOR2I origin = facts.m_edges.GetOrigin();

    auto position = [&]( const VECTOR2I& aPoint ) -> std::pair<double, double>
    {
        return { static_cast<double>( aPoint.x - origin.x ), static_cast<double>( aPoint.y - origin.y ) };
    };

    for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
    {
        if( net->GetNetCode() > 0 )
            facts.m_nets.insert( std::string( net->GetNetname().utf8_str() ) );
    }

    facts.m_copperCount = aBoard.GetCopperLayerCount();

    for( PCB_LAYER_ID layer : LSET::AllCuMask( aBoard.GetCopperLayerCount() ).Seq() )
        facts.m_copperNames.push_back( std::string( aBoard.GetLayerName( layer ).utf8_str() ) );

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        const std::string reference = std::string( footprint->GetReference().utf8_str() );
        auto [x, y] = position( footprint->GetPosition() );

        facts.m_footprints.push_back(
                { reference + "|" + std::string( footprint->GetFPID().GetUniStringLibItemName().utf8_str() ) + "|"
                          + ( footprint->GetLayer() == B_Cu ? "B" : "F" ),
                  { x, y, normalizedDegrees( footprint->GetOrientationDegrees() ) } } );

        for( const PAD* pad : footprint->Pads() )
        {
            auto [padX, padY] = position( pad->GetPosition() );

            // A pad that is only a hole connects nothing, whatever net a file gives it
            if( pad->GetAttribute() != PAD_ATTRIB::NPTH )
            {
                facts.m_padNets.push_back(
                        { reference + "|" + std::string( pad->GetNumber().utf8_str() ) + "|" + netName( *pad ), {} } );
            }

            facts.m_pads.push_back( { reference + "|" + std::string( pad->GetNumber().utf8_str() ) + "|"
                                              + netName( *pad ) + "|"
                                              + std::to_string( static_cast<int>( pad->GetAttribute() ) ),
                                      { padX, padY, static_cast<double>( pad->GetDrillSize().x ),
                                        static_cast<double>( pad->GetDrillSize().y ) } } );
        }
    }

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        const std::string net = netName( *track );

        if( track->Type() == PCB_VIA_T )
        {
            const PCB_VIA* via = static_cast<const PCB_VIA*>( track );
            PCB_LAYER_ID   top = F_Cu;
            PCB_LAYER_ID   bottom = B_Cu;
            via->LayerPair( &top, &bottom );
            auto [x, y] = position( via->GetPosition() );

            facts.m_vias.push_back( { net + "|" + std::to_string( static_cast<int>( via->GetViaType() ) ) + "|"
                                              + std::to_string( top ) + "|" + std::to_string( bottom ),
                                      { x, y, static_cast<double>( via->GetWidth( PADSTACK::ALL_LAYERS ) ),
                                        static_cast<double>( via->GetDrillValue() ) } } );
        }
        else if( track->Type() == PCB_ARC_T )
        {
            const PCB_ARC* arc = static_cast<const PCB_ARC*>( track );
            auto [startX, startY] = position( arc->GetStart() );
            auto [endX, endY] = position( arc->GetEnd() );
            auto [midX, midY] = position( arc->GetMid() );

            // An arc is the same arc from either end
            if( std::make_pair( startX, startY ) > std::make_pair( endX, endY ) )
            {
                std::swap( startX, endX );
                std::swap( startY, endY );
            }

            facts.m_arcs.push_back(
                    { net + "|" + std::to_string( arc->GetLayer() ),
                      { startX, startY, endX, endY, midX, midY, static_cast<double>( arc->GetWidth() ) } } );
        }
        else
        {
            // A track of no length is no copper, and the reader drops it
            if( track->GetStart() == track->GetEnd() )
                continue;

            auto [startX, startY] = position( track->GetStart() );
            auto [endX, endY] = position( track->GetEnd() );

            if( std::make_pair( startX, startY ) > std::make_pair( endX, endY ) )
            {
                std::swap( startX, endX );
                std::swap( startY, endY );
            }

            facts.m_tracks.push_back( { net + "|" + std::to_string( track->GetLayer() ),
                                        { startX, startY, endX, endY, static_cast<double>( track->GetWidth() ) } } );
        }
    }

    for( const ZONE* zone : aBoard.Zones() )
    {
        if( zone->GetIsRuleArea() )
            continue;

        const BOX2I box = zone->Outline()->BBox();
        auto [boxX, boxY] = position( box.GetOrigin() );

        for( PCB_LAYER_ID layer : LSET( zone->GetLayerSet() & LSET::AllCuMask() ).Seq() )
        {
            const std::string bucket = netName( *zone ) + "|" + std::to_string( layer ) + "|"
                                       + std::to_string( zone->GetAssignedPriority() ) + "|"
                                       + ( zone->IsLocked() ? "L" : "U" );

            facts.m_zones.push_back(
                    { bucket,
                      { boxX, boxY, static_cast<double>( box.GetWidth() ), static_cast<double>( box.GetHeight() ),
                        static_cast<double>( static_cast<int>( zone->GetPadConnection() ) ),
                        static_cast<double>( zone->GetThermalReliefGap() ),
                        static_cast<double>( zone->GetThermalReliefSpokeWidth() ),
                        static_cast<double>( zone->GetLocalClearance().value_or( -1 ) ) } } );

            const double squareMillimeter = static_cast<double>( MM ) * MM;
            double       fillArea = 0.0;

            if( zone->HasFilledPolysForLayer( layer ) )
                fillArea = zone->GetFilledPolysList( layer )->Area() / squareMillimeter;

            SHAPE_POLY_SET outlineCopy( *zone->Outline() );

            facts.m_zoneAreas.push_back( { bucket + "|outline", { outlineCopy.Area() / squareMillimeter } } );
            facts.m_zoneAreas.push_back( { bucket + "|fill", { fillArea } } );
        }
    }

    {
        BOARD_DESIGN_SETTINGS&        settings = aBoard.GetDesignSettings();
        std::shared_ptr<NET_SETTINGS> netSettings = settings.m_NetSettings;

        const std::pair<const char*, int> sizes[] = {
            { "min clearance", settings.m_MinClearance },         { "min track width", settings.m_TrackMinWidth },
            { "min via size", settings.m_ViasMinSize },           { "min through drill", settings.m_MinThroughDrill },
            { "hole to hole", settings.m_HoleToHoleMin },         { "edge clearance", settings.m_CopperEdgeClearance },
            { "mask expansion", settings.m_SolderMaskExpansion }, { "paste margin", settings.m_SolderPasteMargin }
        };

        for( const auto& [name, value] : sizes )
            facts.m_settings.push_back( { name, { static_cast<double>( value ) } } );

        auto describe = [&]( const std::string& aName, const NETCLASS& aClass )
        {
            facts.m_netClasses.push_back( { "class|" + aName,
                                            { static_cast<double>( aClass.GetClearanceOpt().value_or( -1 ) ),
                                              static_cast<double>( aClass.GetTrackWidthOpt().value_or( -1 ) ),
                                              static_cast<double>( aClass.GetViaDiameterOpt().value_or( -1 ) ),
                                              static_cast<double>( aClass.GetViaDrillOpt().value_or( -1 ) ) } } );
        };

        describe( "<default>", *netSettings->GetDefaultNetclass() );

        for( const auto& [name, netclass] : netSettings->GetNetclasses() )
        {
            if( !netclass->IsDefault() )
                describe( std::string( name.utf8_str() ), *netclass );
        }

        for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
        {
            if( net->GetNetCode() <= 0 )
                continue;

            std::shared_ptr<NETCLASS> effective = netSettings->GetEffectiveNetClass( net->GetNetname() );
            facts.m_netClasses.push_back( { "net|" + std::string( net->GetNetname().utf8_str() ) + "|"
                                                    + std::string( effective ? effective->GetName().utf8_str() : "" ),
                                            {} } );
        }
    }

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( const FP_3DMODEL& model : footprint->Models() )
        {
            // A linked model is embedded on export (#1184), so the file's name is what stays the same
            const wxString name = model.m_Filename.AfterLast( '/' ).AfterLast( '\\' );

            facts.m_models.push_back(
                    { std::string( footprint->GetReference().utf8_str() ) + "|" + std::string( name.utf8_str() ),
                      { model.m_Offset.x * MM, model.m_Offset.y * MM, model.m_Offset.z * MM,
                        normalizedDegrees( model.m_Rotation.x ) * 1e6, normalizedDegrees( model.m_Rotation.y ) * 1e6,
                        normalizedDegrees( model.m_Rotation.z ) * 1e6, model.m_Opacity * 1e6 } } );
        }
    }

    for( const BOARD_ITEM* item : aBoard.Drawings() )
    {
        if( item->Type() != PCB_DIM_ALIGNED_T && item->Type() != PCB_DIM_RADIAL_T && item->Type() != PCB_DIM_CENTER_T )
            continue;

        const PCB_DIMENSION_BASE* dimension = static_cast<const PCB_DIMENSION_BASE*>( item );
        auto [startX, startY] = position( dimension->GetStart() );
        auto [endX, endY] = position( dimension->GetEnd() );
        const double height =
                item->Type() == PCB_DIM_ALIGNED_T ? static_cast<const PCB_DIM_ALIGNED*>( item )->GetHeight() : 0.0;

        facts.m_dimensions.push_back(
                { std::to_string( item->Type() ) + "|" + std::to_string( item->GetLayer() ),
                  { startX, startY, endX, endY, height, static_cast<double>( dimension->GetLineThickness() ) } } );
    }

    if( hasOutline )
    {
        facts.m_outlineCount = outlines.OutlineCount();

        for( int i = 0; i < outlines.OutlineCount(); i++ )
        {
            facts.m_holeCount += outlines.HoleCount( i );
            facts.m_outlineArea += outlines.COutline( i ).Area();

            for( int hole = 0; hole < outlines.HoleCount( i ); hole++ )
                facts.m_outlineArea -= std::abs( outlines.CHole( i, hole ).Area() );
        }
    }

    return facts;
}


/// Compare two boards by what the writer is meant to keep
BOARD_COMPARISON compareBoards( BOARD& aBefore, BOARD& aAfter )
{
    BOARD_COMPARISON result;
    result.m_boards = 1;

    BOARD_FACTS before = measure( aBefore );
    BOARD_FACTS after = measure( aAfter );

    result.m_nets = static_cast<int>( before.m_nets.size() );
    result.m_footprints = static_cast<int>( before.m_footprints.size() );
    result.m_pads = static_cast<int>( before.m_pads.size() );
    result.m_padNetPairs = static_cast<int>( before.m_padNets.size() );
    result.m_tracks = static_cast<int>( before.m_tracks.size() );
    result.m_arcs = static_cast<int>( before.m_arcs.size() );
    result.m_vias = static_cast<int>( before.m_vias.size() );
    result.m_zones = static_cast<int>( before.m_zones.size() );
    result.m_netClasses = static_cast<int>( before.m_netClasses.size() );
    result.m_settings = static_cast<int>( before.m_settings.size() );
    result.m_models = static_cast<int>( before.m_models.size() );
    result.m_dimensions = static_cast<int>( before.m_dimensions.size() );

    if( before.m_nets != after.m_nets )
        result.Differ( "net names" );

    // The connectivity: which pad of which footprint is on which net
    {
        auto [missing, extra] = unmatched( before.m_padNets, after.m_padNets, 0 );

        // What a board connects must all be written: a pad of the board that the file lost, or put on another net.
        // A pad the second read has and the first did not is the reader finding what it dropped the first time.
        if( missing == 0 )
            result.m_boardsWithEqualConnectivity = 1;

        result.Differ( "pad-to-net connectivity (pad lost or on another net)", missing );
        result.Differ( "pad-to-net connectivity (pad only in the second read)", extra );
    }

    if( before.m_copperCount != after.m_copperCount )
        result.Differ( "copper layer count" );

    if( before.m_copperNames != after.m_copperNames )
        result.Differ( "copper layer names" );

    {
        auto [missing, extra] = unmatched( before.m_footprints, after.m_footprints, LENGTH_TOLERANCE );
        result.Differ( "footprint reference, name, side, position or rotation", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_pads, after.m_pads, LENGTH_TOLERANCE );
        result.Differ( "pad position, hole or type", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_tracks, after.m_tracks, LENGTH_TOLERANCE );
        result.Differ( "track geometry, layer or net", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_arcs, after.m_arcs, LENGTH_TOLERANCE );
        result.Differ( "arc geometry, layer or net", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_vias, after.m_vias, LENGTH_TOLERANCE );
        result.Differ( "via position, size, span, type or net", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_zones, after.m_zones, LENGTH_TOLERANCE );
        result.Differ( "zone net, layer, priority, outline box or rules", missing + extra );
    }

    {
        // An area is held to a part in five hundred and a few hundredths of a square millimeter
        auto [missing, extra] = unmatched( before.m_zoneAreas, after.m_zoneAreas, 0.05, 0.002 );
        result.Differ( "zone outline or poured copper area", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_netClasses, after.m_netClasses, LENGTH_TOLERANCE );
        result.Differ( "net class values or net assignment", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_settings, after.m_settings, LENGTH_TOLERANCE );
        result.Differ( "board minimum or mask setting", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_models, after.m_models, LENGTH_TOLERANCE );
        result.Differ( "3D model reference or placement", missing + extra );
    }

    {
        auto [missing, extra] = unmatched( before.m_dimensions, after.m_dimensions, LENGTH_TOLERANCE );
        result.Differ( "dimension kind, layer, points or height", missing + extra );
    }

    if( before.m_outlineCount != after.m_outlineCount || before.m_holeCount != after.m_holeCount )
        result.Differ( "outline count or cutout count" );

    // Arcs come back as the arcs they were; the area is checked to a part in a thousand
    if( std::abs( before.m_outlineArea - after.m_outlineArea ) > std::max( 1e9, 0.001 * before.m_outlineArea ) )
        result.Differ( "outline area" );

    if( std::abs( before.m_edges.GetWidth() - after.m_edges.GetWidth() ) > 2 * LENGTH_TOLERANCE
        || std::abs( before.m_edges.GetHeight() - after.m_edges.GetHeight() ) > 2 * LENGTH_TOLERANCE )
    {
        result.Differ( "outline size" );
    }

    // A difference of zero is not an entry
    for( auto it = result.m_differences.begin(); it != result.m_differences.end(); )
        it = it->second == 0 ? result.m_differences.erase( it ) : std::next( it );

    if( result.m_differences.empty() )
        result.m_boardsWithNoDifference = 1;

    return result;
}


wxFileName tempBoard( const wxString& aStem )
{
    return wxFileName( wxFileName::GetTempDir(), aStem + wxS( ".PcbDoc" ) );
}


/// Write \a aBoard, read it back and compare. \a aLosses gets what the writer left out.
BOARD_COMPARISON roundTripBoard( BOARD& aBoard, const wxString& aStem, std::map<wxString, int>* aLosses = nullptr,
                                 std::unique_ptr<BOARD>* aReadBack = nullptr )
{
    const wxFileName path = tempBoard( aStem );

    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), aBoard );

    if( aLosses )
    {
        for( const auto& [reason, count] : writer.GetLosses() )
            ( *aLosses )[reason] += count;
    }

    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back;

    try
    {
        back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    }
    catch( ... )
    {
        wxRemoveFile( path.GetFullPath() );
        throw;
    }

    if( !std::getenv( "KICTIUM_PCBDOC_ROUNDTRIP_KEEP" ) )
        wxRemoveFile( path.GetFullPath() );

    BOARD_COMPARISON result = compareBoards( aBoard, *back );

    if( aReadBack )
        *aReadBack = std::move( back );

    return result;
}


void report( const std::string& aLabel, const BOARD_COMPARISON& aResult )
{
    std::cout << aLabel << ": " << aResult.m_boards << " boards, " << aResult.m_nets << " nets, "
              << aResult.m_footprints << " footprints, " << aResult.m_pads << " pads, " << aResult.m_tracks
              << " tracks, " << aResult.m_arcs << " arcs, " << aResult.m_vias << " vias, " << aResult.m_zones
              << " zone layers, " << aResult.m_netClasses << " net class entries, " << aResult.m_models
              << " 3D models, " << aResult.m_dimensions << " dimensions; connectivity equal in "
              << aResult.m_boardsWithEqualConnectivity << " boards, no difference at all in "
              << aResult.m_boardsWithNoDifference << " boards, " << aResult.DifferenceCount() << " differences"
              << std::endl;

    for( const auto& [kind, count] : aResult.m_differences )
        std::cout << "    differs: " << kind << ": " << count << std::endl;
}


NETINFO_ITEM* addNet( BOARD& aBoard, const wxString& aName )
{
    NETINFO_ITEM* net = new NETINFO_ITEM( &aBoard, aName );
    aBoard.Add( net );
    return net;
}


PAD* addPad( FOOTPRINT& aFootprint, const wxString& aNumber, const VECTOR2I& aPosition, PAD_ATTRIB aAttribute,
             PAD_SHAPE aShape, const VECTOR2I& aSize, NETINFO_ITEM* aNet )
{
    PAD* pad = new PAD( &aFootprint );
    pad->SetNumber( aNumber );
    pad->SetPosition( aPosition );
    pad->SetAttribute( aAttribute );
    pad->SetShape( PADSTACK::ALL_LAYERS, aShape );
    pad->SetSize( PADSTACK::ALL_LAYERS, aSize );

    if( aAttribute == PAD_ATTRIB::PTH )
    {
        pad->SetLayerSet( PAD::PTHMask() );
        pad->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
        pad->SetDrillSize( VECTOR2I( 800000, 800000 ) );
    }
    else
    {
        pad->SetLayerSet( PAD::SMDMask() );
    }

    pad->SetNet( aNet );
    aFootprint.Add( pad );
    return pad;
}


FOOTPRINT* addFootprint( BOARD& aBoard, const wxString& aReference, const wxString& aName, const VECTOR2I& aPosition )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetFPID( LIB_ID( wxS( "Library" ), aName ) );
    footprint->SetReference( aReference );
    footprint->SetValue( wxS( "value" ) );
    footprint->SetPosition( aPosition );
    footprint->Reference().SetLayer( F_SilkS );
    footprint->Reference().SetPosition( aPosition + VECTOR2I( 0, -2 * MM ) );
    footprint->Value().SetLayer( F_Fab );
    footprint->Value().SetPosition( aPosition + VECTOR2I( 0, 2 * MM ) );
    aBoard.Add( footprint );
    return footprint;
}


/// A four-layer board with an outline of straight edges and a round corner, three footprints on both sides, tracks, arcs,
/// every kind of via and some free text
/// A STEP file for a model the synthetic board links, in the temporary directory
wxString syntheticModelFile( const wxString& aName )
{
    const wxString path = wxFileName( wxFileName::GetTempDir(), aName ).GetFullPath();
    std::ofstream  file( path.fn_str(), std::ios::binary );
    file << "ISO-10303-21;\nHEADER;\nENDSEC;\nDATA;\nENDSEC;\nEND-ISO-10303-21;\n";
    return path;
}


std::unique_ptr<BOARD> syntheticBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 4 );
    board->SetLayerName( F_Cu, wxS( "Signal Top" ) );
    board->SetLayerName( In1_Cu, wxS( "Ground" ) );
    board->SetLayerName( In2_Cu, wxS( "Power" ) );
    board->SetLayerName( B_Cu, wxS( "Signal Bottom" ) );

    NETINFO_ITEM* vcc = addNet( *board, wxS( "VCC" ) );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );
    NETINFO_ITEM* signal = addNet( *board, wxS( "/sheet/SIGNAL" ) );

    // The outline: 40 x 30 mm, the upper right corner rounded with a 5 mm radius
    auto edge = [&]( SHAPE_T aShape, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( board.get(), aShape );
        shape->SetLayer( Edge_Cuts );
        shape->SetStart( aStart );
        shape->SetEnd( aEnd );
        shape->SetWidth( 100000 );
        board->Add( shape );
        return shape;
    };

    edge( SHAPE_T::SEGMENT, VECTOR2I( 0, 0 ), VECTOR2I( 35 * MM, 0 ) );
    edge( SHAPE_T::SEGMENT, VECTOR2I( 40 * MM, 5 * MM ), VECTOR2I( 40 * MM, 30 * MM ) );
    edge( SHAPE_T::SEGMENT, VECTOR2I( 40 * MM, 30 * MM ), VECTOR2I( 0, 30 * MM ) );
    edge( SHAPE_T::SEGMENT, VECTOR2I( 0, 30 * MM ), VECTOR2I( 0, 0 ) );

    {
        PCB_SHAPE* arc = new PCB_SHAPE( board.get(), SHAPE_T::ARC );
        arc->SetLayer( Edge_Cuts );
        arc->SetArcGeometry( VECTOR2I( 35 * MM, 0 ), VECTOR2I( 35 * MM + 3535534, 5 * MM - 3535534 ),
                             VECTOR2I( 40 * MM, 5 * MM ) );
        arc->SetWidth( 100000 );
        board->Add( arc );
    }

    // A round cutout inside the board
    {
        PCB_SHAPE* circle = new PCB_SHAPE( board.get(), SHAPE_T::CIRCLE );
        circle->SetLayer( Edge_Cuts );
        circle->SetCenter( VECTOR2I( 30 * MM, 20 * MM ) );
        circle->SetEnd( VECTOR2I( 32 * MM, 20 * MM ) );
        circle->SetWidth( 100000 );
        board->Add( circle );
    }

    // Two small parts on top, one turned, and a connector's pins turned on the bottom
    FOOTPRINT* resistor = addFootprint( *board, wxS( "R1" ), wxS( "R_0603" ), VECTOR2I( 8 * MM, 8 * MM ) );
    addPad( *resistor, wxS( "1" ), VECTOR2I( 7 * MM, 8 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::ROUNDRECT,
            VECTOR2I( 900000, 1000000 ), vcc );
    addPad( *resistor, wxS( "2" ), VECTOR2I( 9 * MM, 8 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::ROUNDRECT,
            VECTOR2I( 900000, 1000000 ), signal );

    FOOTPRINT* capacitor = addFootprint( *board, wxS( "C7" ), wxS( "C_0402" ), VECTOR2I( 20 * MM, 12 * MM ) );
    addPad( *capacitor, wxS( "1" ), VECTOR2I( 19500000, 12 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::RECTANGLE,
            VECTOR2I( 600000, 700000 ), signal );
    addPad( *capacitor, wxS( "2" ), VECTOR2I( 20500000, 12 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::RECTANGLE,
            VECTOR2I( 600000, 700000 ), gnd );
    capacitor->SetOrientationDegrees( 90 );

    FOOTPRINT* header = addFootprint( *board, wxS( "J1" ), wxS( "PinHeader_1x03" ), VECTOR2I( 6 * MM, 22 * MM ) );
    addPad( *header, wxS( "1" ), VECTOR2I( 6 * MM, 22 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::RECTANGLE,
            VECTOR2I( 1600000, 1600000 ), vcc );
    addPad( *header, wxS( "2" ), VECTOR2I( 6 * MM, 24540000 ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), signal );
    addPad( *header, wxS( "3" ), VECTOR2I( 6 * MM, 27080000 ), PAD_ATTRIB::PTH, PAD_SHAPE::OVAL,
            VECTOR2I( 1600000, 2000000 ), gnd );
    header->Flip( header->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );
    header->SetOrientationDegrees( 270 );

    // A line of silkscreen and some free text
    {
        PCB_SHAPE* line = new PCB_SHAPE( resistor, SHAPE_T::SEGMENT );
        line->SetLayer( F_SilkS );
        line->SetStart( VECTOR2I( 6 * MM, 7 * MM ) );
        line->SetEnd( VECTOR2I( 10 * MM, 7 * MM ) );
        line->SetWidth( 150000 );
        resistor->Add( line );

        PCB_TEXT* text = new PCB_TEXT( board.get() );
        text->SetLayer( F_SilkS );
        text->SetText( wxS( "REV A" ) );
        text->SetPosition( VECTOR2I( 25 * MM, 4 * MM ) );
        text->SetTextSize( VECTOR2I( 1 * MM, 1 * MM ) );
        board->Add( text );
    }

    // Tracks on three layers and an arc
    auto track = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd, PCB_LAYER_ID aLayer, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* segment = new PCB_TRACK( board.get() );
        segment->SetStart( aStart );
        segment->SetEnd( aEnd );
        segment->SetWidth( 200000 );
        segment->SetLayer( aLayer );
        segment->SetNet( aNet );
        board->Add( segment );
    };

    track( VECTOR2I( 9 * MM, 8 * MM ), VECTOR2I( 15 * MM, 8 * MM ), F_Cu, signal );
    track( VECTOR2I( 15 * MM, 8 * MM ), VECTOR2I( 19500000, 12 * MM ), F_Cu, signal );
    track( VECTOR2I( 7 * MM, 8 * MM ), VECTOR2I( 7 * MM, 14 * MM ), In2_Cu, vcc );
    track( VECTOR2I( 20 * MM, 14 * MM ), VECTOR2I( 20 * MM, 25 * MM ), B_Cu, gnd );

    {
        PCB_ARC* arc = new PCB_ARC( board.get() );
        arc->SetStart( VECTOR2I( 20 * MM, 25 * MM ) );
        arc->SetMid( VECTOR2I( 22 * MM, 27 * MM ) );
        arc->SetEnd( VECTOR2I( 24 * MM, 25 * MM ) );
        arc->SetWidth( 200000 );
        arc->SetLayer( B_Cu );
        arc->SetNet( gnd );
        board->Add( arc );
    }

    // Through, blind and buried vias
    auto via =
            [&]( const VECTOR2I& aPosition, VIATYPE aType, PCB_LAYER_ID aTop, PCB_LAYER_ID aBottom, NETINFO_ITEM* aNet )
    {
        PCB_VIA* item = new PCB_VIA( board.get() );
        item->SetPosition( aPosition );
        item->SetViaType( aType );
        item->SetLayerPair( aTop, aBottom );
        item->SetWidth( PADSTACK::ALL_LAYERS, 600000 );
        item->SetDrill( 300000 );
        item->SetNet( aNet );
        board->Add( item );
    };

    via( VECTOR2I( 15 * MM, 15 * MM ), VIATYPE::THROUGH, F_Cu, B_Cu, gnd );
    via( VECTOR2I( 16 * MM, 15 * MM ), VIATYPE::BLIND, F_Cu, In1_Cu, signal );
    via( VECTOR2I( 17 * MM, 15 * MM ), VIATYPE::BURIED, In1_Cu, In2_Cu, vcc );
    via( VECTOR2I( 18 * MM, 15 * MM ), VIATYPE::BLIND, In2_Cu, B_Cu, gnd );

    // Net classes, and the smallest sizes and the masks the rules carry
    {
        BOARD_DESIGN_SETTINGS&        settings = board->GetDesignSettings();
        std::shared_ptr<NET_SETTINGS> netSettings = settings.m_NetSettings;

        settings.m_MinClearance = 200000;
        settings.m_TrackMinWidth = 150000;
        settings.m_ViasMinSize = 500000;
        settings.m_MinThroughDrill = 250000;
        settings.m_HoleToHoleMin = 250000;
        settings.m_CopperEdgeClearance = 300000;
        settings.m_SolderMaskExpansion = 50000;
        settings.m_SolderPasteMargin = -20000;

        std::shared_ptr<NETCLASS> defaults = netSettings->GetDefaultNetclass();
        defaults->SetClearance( 200000 );
        defaults->SetTrackWidth( 250000 );
        defaults->SetViaDiameter( 600000 );
        defaults->SetViaDrill( 300000 );

        std::shared_ptr<NETCLASS> power = std::make_shared<NETCLASS>( wxS( "Power" ), false );
        power->SetClearance( 300000 );
        power->SetTrackWidth( 500000 );
        power->SetViaDiameter( 1000000 );
        power->SetViaDrill( 500000 );
        netSettings->SetNetclass( wxS( "Power" ), power );
        netSettings->SetNetclassPatternAssignment( wxS( "VCC" ), wxS( "Power" ) );
        netSettings->SetNetclassPatternAssignment( wxS( "GND" ), wxS( "Power" ) );
        netSettings->RecomputeEffectiveNetclasses();

        for( NETINFO_ITEM* net : board->GetNetInfo() )
        {
            if( net->GetNetCode() > 0 )
                net->SetNetClass( netSettings->GetEffectiveNetClass( net->GetNetname() ) );
        }
    }

    // Copper pours: a ground plane with a hole poured out of it, a power pour on both outer layers, and a hatched one
    {
        auto pour = [&]( NETINFO_ITEM* aNet, const std::vector<PCB_LAYER_ID>& aLayers, unsigned aPriority,
                         const VECTOR2I& aCorner, const VECTOR2I& aOpposite, bool aIsHatched )
        {
            ZONE* zone = new ZONE( board.get() );
            LSET  layers;

            for( PCB_LAYER_ID layer : aLayers )
                layers.set( layer );

            zone->SetLayerSet( layers );
            zone->SetNet( aNet );
            zone->SetAssignedPriority( aPriority );
            zone->SetPadConnection( ZONE_CONNECTION::THERMAL );
            zone->SetThermalReliefGap( 500000 );
            zone->SetThermalReliefSpokeWidth( 250000 );
            zone->SetLocalClearance( 200000 );

            zone->Outline()->NewOutline();
            zone->Outline()->Append( aCorner.x, aCorner.y );
            zone->Outline()->Append( aOpposite.x, aCorner.y );
            zone->Outline()->Append( aOpposite.x, aOpposite.y );
            zone->Outline()->Append( aCorner.x, aOpposite.y );

            if( aIsHatched )
            {
                zone->SetFillMode( ZONE_FILL_MODE::HATCH_PATTERN );
                zone->SetHatchThickness( 300000 );
                zone->SetHatchGap( 700000 );
                zone->SetHatchOrientation( ANGLE_45 );
            }

            for( PCB_LAYER_ID layer : aLayers )
            {
                SHAPE_POLY_SET fill;

                if( aIsHatched )
                {
                    // Three bars of what a hatch leaves
                    for( int bar = 0; bar < 3; bar++ )
                    {
                        const int x = aCorner.x + 2 * MM + bar * 4 * MM;
                        fill.NewOutline();
                        fill.Append( x, aCorner.y + MM );
                        fill.Append( x + 300000, aCorner.y + MM );
                        fill.Append( x + 300000, aOpposite.y - MM );
                        fill.Append( x, aOpposite.y - MM );
                    }
                }
                else
                {
                    fill.NewOutline();
                    fill.Append( aCorner.x, aCorner.y );
                    fill.Append( aOpposite.x, aCorner.y );
                    fill.Append( aOpposite.x, aOpposite.y );
                    fill.Append( aCorner.x, aOpposite.y );

                    // A hole where something else is
                    const int holeSize = 3 * MM;
                    const int hx = aCorner.x + 5 * MM;
                    const int hy = aCorner.y + 5 * MM;
                    const int hole = fill.NewHole();
                    fill.Append( hx, hy, 0, hole );
                    fill.Append( hx + holeSize, hy, 0, hole );
                    fill.Append( hx + holeSize, hy + holeSize, 0, hole );
                    fill.Append( hx, hy + holeSize, 0, hole );
                }

                zone->SetFilledPolysList( layer, fill );
            }

            zone->SetIsFilled( true );
            zone->SetNeedRefill( false );
            board->Add( zone );
        };

        pour( gnd, { In1_Cu }, 0, VECTOR2I( 2 * MM, 2 * MM ), VECTOR2I( 38 * MM, 28 * MM ), false );
        pour( vcc, { F_Cu, B_Cu }, 2, VECTOR2I( 3 * MM, 3 * MM ), VECTOR2I( 12 * MM, 20 * MM ), false );
        pour( vcc, { In2_Cu }, 1, VECTOR2I( 2 * MM, 2 * MM ), VECTOR2I( 20 * MM, 28 * MM ), true );
    }

    // 3D models: one linked, one embedded, one on a part that is turned and on the bottom
    {
        FP_3DMODEL linked;
        linked.m_Filename = syntheticModelFile( wxS( "R_0603.step" ) );
        linked.m_Offset = VECTOR3D( 1.0, 0.5, 0.3 );
        linked.m_Rotation = VECTOR3D( 0, 0, 90 );
        linked.m_Opacity = 0.75;
        resistor->Models().push_back( linked );

        EMBEDDED_FILES::EMBEDDED_FILE* file = new EMBEDDED_FILES::EMBEDDED_FILE();
        file->name = wxS( "C_0402.step" );
        file->type = EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::MODEL;
        const std::string content = "ISO-10303-21;\nHEADER;\nENDSEC;\nDATA;\nENDSEC;\nEND-ISO-10303-21;\n";
        file->decompressedData.assign( content.begin(), content.end() );
        EMBEDDED_FILES::CompressAndEncode( *file );
        capacitor->GetEmbeddedFiles()->AddFile( file );

        FP_3DMODEL embedded;
        embedded.m_Filename = file->GetLink();
        embedded.m_Offset = VECTOR3D( -0.25, 0.75, 0.0 );
        embedded.m_Rotation = VECTOR3D( 0, 0, 180 );
        capacitor->Models().push_back( embedded );

        FP_3DMODEL bottom;
        bottom.m_Filename = syntheticModelFile( wxS( "PinHeader_1x03.step" ) );
        bottom.m_Offset = VECTOR3D( 2.54, -1.27, 0.0 );
        bottom.m_Rotation = VECTOR3D( 0, 0, 30 );
        header->Models().push_back( bottom );
    }

    // Dimensions: aligned (with the crossbar to one side), radial and center
    {
        PCB_DIM_ALIGNED* aligned = new PCB_DIM_ALIGNED( board.get(), PCB_DIM_ALIGNED_T );
        aligned->SetLayer( User_1 );
        aligned->SetStart( VECTOR2I( 5 * MM, 26 * MM ) );
        aligned->SetEnd( VECTOR2I( 15 * MM, 26 * MM ) );
        aligned->SetHeight( -2 * MM );
        aligned->SetLineThickness( 150000 );
        board->Add( aligned );

        PCB_DIM_ALIGNED* slanted = new PCB_DIM_ALIGNED( board.get(), PCB_DIM_ALIGNED_T );
        slanted->SetLayer( User_1 );
        slanted->SetStart( VECTOR2I( 25 * MM, 3 * MM ) );
        slanted->SetEnd( VECTOR2I( 33 * MM, 9 * MM ) );
        slanted->SetHeight( 2 * MM );
        slanted->SetLineThickness( 150000 );
        board->Add( slanted );

        PCB_DIM_RADIAL* radial = new PCB_DIM_RADIAL( board.get() );
        radial->SetLayer( User_1 );
        radial->SetStart( VECTOR2I( 30 * MM, 20 * MM ) );
        radial->SetEnd( VECTOR2I( 32 * MM, 20 * MM ) );
        radial->SetTextPos( VECTOR2I( 34 * MM, 22 * MM ) );
        radial->SetLineThickness( 150000 );
        board->Add( radial );

        PCB_DIM_CENTER* center = new PCB_DIM_CENTER( board.get() );
        center->SetLayer( User_1 );
        center->SetStart( VECTOR2I( 30 * MM, 20 * MM ) );
        center->SetEnd( VECTOR2I( 33 * MM, 20 * MM ) );
        center->SetLineThickness( 150000 );
        board->Add( center );
    }

    return board;
}


/// Every .PcbDoc below \a aDirectory
std::vector<wxString> boardsIn( const wxString& aDirectory )
{
    wxArrayString files;
    wxDir::GetAllFiles( aDirectory, &files, wxS( "*.PcbDoc" ), wxDIR_FILES | wxDIR_DIRS );
    files.Sort();

    std::vector<wxString> result;

    for( const wxString& file : files )
    {
        // GetAllFiles matches in any case; the compound file formats of the other products end differently
        if( wxFileName( file ).GetExt().CmpNoCase( wxS( "PcbDoc" ) ) == 0 )
            result.push_back( file );
    }

    return result;
}


/// Read, write and read again each board; \a aVerbose says which kinds of difference each had
BOARD_COMPARISON roundTripBoards( const std::vector<wxString>& aFiles, std::map<wxString, int>& aLosses,
                                  int& aUnreadable, int& aUnwritable, bool aIsVerbose, bool aNameThem )
{
    BOARD_COMPARISON total;
    int              index = 0;

    for( const wxString& file : aFiles )
    {
        index++;
        PCB_IO_ALTIUM_DESIGNER plugin;
        std::unique_ptr<BOARD> board;

        try
        {
            board = plugin.LoadBoard( file, nullptr );
        }
        catch( ... )
        {
            aUnreadable++;
            continue;
        }

        try
        {
            BOARD_COMPARISON result = roundTripBoard( *board, wxS( "kictium_pcbdoc_data" ), &aLosses );

            if( aIsVerbose && result.DifferenceCount() > 0 )
            {
                std::cout << ( aNameThem ? std::string( wxFileName( file ).GetName().utf8_str() )
                                         : "board " + std::to_string( index ) )
                          << ": " << result.DifferenceCount() << " differences" << std::endl;

                for( const auto& [kind, count] : result.m_differences )
                    std::cout << "    " << kind << ": " << count << std::endl;
            }

            total.Add( result );
        }
        catch( ... )
        {
            aUnwritable++;
        }
    }

    return total;
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumPcbDocWriter )


/// Every board of the test data: read, write, read again
BOOST_AUTO_TEST_CASE( BoardsInTheTestData )
{
    const wxString directory = wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "plugins" );

    std::vector<wxString>   files = boardsIn( directory );
    std::map<wxString, int> losses;
    int                     unreadable = 0;
    int                     unwritable = 0;

    BOARD_COMPARISON total = roundTripBoards( files, losses, unreadable, unwritable, true, true );

    std::cout << files.size() << " boards found, " << unreadable << " not read, " << unwritable << " not written"
              << std::endl;
    report( "test data", total );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_GT( total.m_boards, 0 );
    BOOST_CHECK_EQUAL( unwritable, 0 );

    // What the board connects is the point of a board: every board keeps it
    BOOST_CHECK_EQUAL( total.m_boardsWithEqualConnectivity, total.m_boards );
    BOOST_CHECK_EQUAL( total.m_differences["net names"], 0 );
    BOOST_CHECK_EQUAL( total.m_differences["pad-to-net connectivity (pad lost or on another net)"], 0 );
    BOOST_CHECK_EQUAL( total.m_differences["copper layer count"], 0 );
}


/// A board made here: layers, an outline with an arc and a cutout, footprints on both sides, copper of every kind
BOOST_AUTO_TEST_CASE( SyntheticBoard )
{
    std::unique_ptr<BOARD>  board = syntheticBoard();
    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;

    BOARD_COMPARISON result = roundTripBoard( *board, wxS( "kictium_pcbdoc_synthetic" ), &losses, &back );
    report( "synthetic board", result );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_EQUAL( result.DifferenceCount(), 0 );
    BOOST_CHECK_EQUAL( back->GetCopperLayerCount(), 4 );
    BOOST_CHECK_EQUAL( back->Footprints().size(), 3u );
    BOOST_CHECK_EQUAL( result.m_vias, 4 );

    // The second pass is a fixed point: what the reader makes of a written board writes the same board again
    std::map<wxString, int> againLosses;
    BOARD_COMPARISON        again = roundTripBoard( *back, wxS( "kictium_pcbdoc_synthetic_again" ), &againLosses );

    for( const auto& [reason, count] : againLosses )
        std::cout << "    left out on the second pass: " << reason << ": " << count << std::endl;

    BOOST_CHECK_EQUAL( again.DifferenceCount(), 0 );
}


/// The copper pours read back as zones, each on one layer with its outline, net, priority and poured copper
BOOST_AUTO_TEST_CASE( CopperPours )
{
    std::unique_ptr<BOARD>  board = syntheticBoard();
    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;

    roundTripBoard( *board, wxS( "kictium_pcbdoc_pours" ), &losses, &back );

    // Three zones, one of them on two layers: four polygons
    int                           hatched = 0;
    std::map<std::string, int>    layersOfNet;
    std::set<std::pair<int, int>> layerAndPriority;

    for( const ZONE* zone : back->Zones() )
    {
        if( zone->GetIsRuleArea() )
            continue;

        layersOfNet[netName( *zone )]++;
        layerAndPriority.insert(
                { static_cast<int>( zone->GetFirstLayer() ), static_cast<int>( zone->GetAssignedPriority() ) } );

        if( zone->GetFillMode() == ZONE_FILL_MODE::HATCH_PATTERN )
        {
            hatched++;
            BOOST_CHECK_CLOSE( static_cast<double>( zone->GetHatchGap() ), 700000.0, 0.01 );
            BOOST_CHECK_CLOSE( static_cast<double>( zone->GetHatchThickness() ), 300000.0, 0.01 );
            BOOST_CHECK_CLOSE( zone->GetHatchOrientation().AsDegrees(), 45.0, 0.01 );
        }

        BOOST_CHECK( zone->IsFilled() );
        BOOST_CHECK( zone->HasFilledPolysForLayer( zone->GetFirstLayer() ) );
    }

    BOOST_CHECK_EQUAL( hatched, 1 );
    BOOST_CHECK_EQUAL( layersOfNet["GND"], 1 );
    BOOST_CHECK_EQUAL( layersOfNet["VCC"], 3 );
    BOOST_CHECK( layerAndPriority.count( { In1_Cu, 0 } ) );
    BOOST_CHECK( layerAndPriority.count( { In2_Cu, 1 } ) );
    BOOST_CHECK( layerAndPriority.count( { F_Cu, 2 } ) );
    BOOST_CHECK( layerAndPriority.count( { B_Cu, 2 } ) );

    // The pad connection and the thermal relief come back through the polygon connect rule
    for( const ZONE* zone : back->Zones() )
    {
        if( zone->GetIsRuleArea() )
            continue;

        BOOST_CHECK( zone->GetPadConnection() == ZONE_CONNECTION::THERMAL );
        BOOST_CHECK_EQUAL( zone->GetThermalReliefGap(), 500000 );
        BOOST_CHECK_EQUAL( zone->GetThermalReliefSpokeWidth(), 250000 );
    }
}


/// The net classes, component classes and rules, read from the streams of the file
BOOST_AUTO_TEST_CASE( ClassesAndRules )
{
    std::unique_ptr<BOARD> board = syntheticBoard();

    {
        COMPONENT_CLASS_MANAGER& manager = board->GetComponentClassManager();
        COMPONENT_CLASS*         passives = manager.GetEffectiveStaticComponentClass( { wxS( "Passives" ) } );

        for( FOOTPRINT* footprint : board->Footprints() )
        {
            if( footprint->GetReference() == wxS( "R1" ) || footprint->GetReference() == wxS( "C7" ) )
                footprint->SetStaticComponentClass( passives );
        }
    }

    ALTIUM_PCBDOC_WRITER     writer;
    std::vector<uint8_t>     bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE file( bytes.data(), bytes.size() );

    // The classes
    {
        const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Classes6", "Data" } );
        BOOST_REQUIRE( entry );

        ALTIUM_BINARY_PARSER                         reader( file, entry );
        std::map<std::string, std::set<std::string>> members;
        std::map<std::string, ALTIUM_CLASS_KIND>     kinds;
        std::map<std::string, bool>                  isSuper;

        while( reader.GetRemainingBytes() >= 4 )
        {
            ACLASS6     record( reader );
            std::string name( record.name.utf8_str() );

            kinds[name] = record.kind;
            isSuper[name] = record.superClass;

            for( const wxString& member : record.names )
                members[name].insert( std::string( member.utf8_str() ) );
        }

        BOOST_CHECK( kinds["All Nets"] == ALTIUM_CLASS_KIND::NET_CLASS );
        BOOST_CHECK( isSuper["All Nets"] );
        BOOST_CHECK_EQUAL( members["All Nets"].size(), 3u );

        BOOST_CHECK( kinds["Power"] == ALTIUM_CLASS_KIND::NET_CLASS );
        BOOST_CHECK( !isSuper["Power"] );
        BOOST_CHECK( members["Power"] == ( std::set<std::string>{ "VCC", "GND" } ) );

        BOOST_CHECK( kinds["Passives"] == ALTIUM_CLASS_KIND::SOURCE_SCHEMATIC_CLASS );
        BOOST_CHECK( members["Passives"] == ( std::set<std::string>{ "R1", "C7" } ) );
        BOOST_CHECK( isSuper["All Components"] );
        BOOST_CHECK_EQUAL( members["All Components"].size(), 3u );
    }

    // The rules, each with the value the board has
    {
        const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Rules6", "Data" } );
        BOOST_REQUIRE( entry );

        ALTIUM_BINARY_PARSER                            reader( file, entry );
        std::map<ALTIUM_RULE_KIND, std::vector<ARULE6>> byKind;

        while( reader.GetRemainingBytes() >= 4 )
        {
            ARULE6 rule( reader );
            byKind[rule.kind].push_back( rule );
        }

        auto close = [&]( int aActual, int aExpected )
        {
            BOOST_CHECK_SMALL( std::abs( aActual - aExpected ), 20 );
        };

        // Clearance: the class, the polygons and everything, in the order of their priority
        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::CLEARANCE].size(), 3u );
        BOOST_CHECK( byKind[ALTIUM_RULE_KIND::CLEARANCE][0].scope1expr == wxS( "InNetClass('Power')" ) );
        BOOST_CHECK( byKind[ALTIUM_RULE_KIND::CLEARANCE][1].scope1expr == wxS( "InPolygon" ) );
        BOOST_CHECK( byKind[ALTIUM_RULE_KIND::CLEARANCE][2].scope1expr == wxS( "All" ) );
        BOOST_CHECK_EQUAL( byKind[ALTIUM_RULE_KIND::CLEARANCE][0].priority, 1 );
        BOOST_CHECK_EQUAL( byKind[ALTIUM_RULE_KIND::CLEARANCE][2].priority, 3 );
        close( byKind[ALTIUM_RULE_KIND::CLEARANCE][0].clearanceGap, 300000 );
        close( byKind[ALTIUM_RULE_KIND::CLEARANCE][1].clearanceGap, 200000 );
        close( byKind[ALTIUM_RULE_KIND::CLEARANCE][2].clearanceGap, 200000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::WIDTH].size(), 2u );
        close( byKind[ALTIUM_RULE_KIND::WIDTH][0].preferredWidth, 500000 );
        close( byKind[ALTIUM_RULE_KIND::WIDTH][1].preferredWidth, 250000 );
        close( byKind[ALTIUM_RULE_KIND::WIDTH][1].minLimit, 150000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS].size(), 2u );
        close( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS][0].width, 1000000 );
        close( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS][0].holeWidth, 500000 );
        close( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS][1].width, 600000 );
        close( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS][1].holeWidth, 300000 );
        close( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS][1].minWidth, 500000 );
        close( byKind[ALTIUM_RULE_KIND::ROUTING_VIAS][1].minHoleWidth, 250000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::HOLE_SIZE].size(), 1u );
        close( byKind[ALTIUM_RULE_KIND::HOLE_SIZE][0].minLimit, 250000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::HOLE_TO_HOLE_CLEARANCE].size(), 1u );
        close( byKind[ALTIUM_RULE_KIND::HOLE_TO_HOLE_CLEARANCE][0].clearanceGap, 250000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::BOARD_OUTLINE_CLEARANCE].size(), 1u );
        close( byKind[ALTIUM_RULE_KIND::BOARD_OUTLINE_CLEARANCE][0].clearanceGap, 300000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::SOLDER_MASK_EXPANSION].size(), 1u );
        close( byKind[ALTIUM_RULE_KIND::SOLDER_MASK_EXPANSION][0].soldermaskExpansion, 50000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::PASTE_MASK_EXPANSION].size(), 1u );
        close( byKind[ALTIUM_RULE_KIND::PASTE_MASK_EXPANSION][0].pastemaskExpansion, -20000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::POLYGON_CONNECT].size(), 1u );
        BOOST_CHECK( byKind[ALTIUM_RULE_KIND::POLYGON_CONNECT][0].polygonconnectStyle == ALTIUM_CONNECT_STYLE::RELIEF );
        close( byKind[ALTIUM_RULE_KIND::POLYGON_CONNECT][0].polygonconnectAirgapwidth, 500000 );
        close( byKind[ALTIUM_RULE_KIND::POLYGON_CONNECT][0].polygonconnectReliefconductorwidth, 250000 );

        BOOST_REQUIRE_EQUAL( byKind[ALTIUM_RULE_KIND::PLANE_CLEARANCE].size(), 1u );
        close( byKind[ALTIUM_RULE_KIND::PLANE_CLEARANCE][0].planeclearanceClearance, 200000 );
    }
}


/// Boards in a directory named by KICTIUM_PCBDOC_ROUNDTRIP_DIR, reported as counts
namespace
{

std::vector<uint8_t> streamBytes( const ALTIUM_PCB_COMPOUND_FILE& aFile, const std::string& aStorage,
                                  const std::string& aStream )
{
    const CFB::COMPOUND_FILE_ENTRY* entry = aFile.FindStream( { aStorage, aStream } );
    BOOST_REQUIRE_MESSAGE( entry, "no stream " << aStorage << "/" << aStream );

    std::vector<uint8_t> bytes( static_cast<size_t>( entry->size ) );

    if( entry->size > 0 )
        aFile.GetCompoundFileReader().ReadFile( entry, 0, reinterpret_cast<char*>( bytes.data() ), entry->size );

    return bytes;
}


uint32_t u32At( const std::vector<uint8_t>& aBytes, size_t aOffset )
{
    BOOST_REQUIRE_LE( aOffset + 4, aBytes.size() );
    return aBytes[aOffset] | ( aBytes[aOffset + 1] << 8 ) | ( aBytes[aOffset + 2] << 16 )
           | ( static_cast<uint32_t>( aBytes[aOffset + 3] ) << 24 );
}


/// The text of a property block, "|KEY=VALUE|..." with a terminating zero, as a map; \a aLength is the block's length
std::map<std::string, std::string> propertiesAt( const std::vector<uint8_t>& aBytes, size_t aOffset, size_t aLength )
{
    BOOST_REQUIRE_LE( aOffset + aLength, aBytes.size() );
    BOOST_REQUIRE_GT( aLength, 0u );
    BOOST_CHECK_EQUAL( aBytes[aOffset + aLength - 1], 0 ); // the terminator

    std::string                        text( reinterpret_cast<const char*>( &aBytes[aOffset] ), aLength - 1 );
    std::map<std::string, std::string> properties;
    size_t                             start = 0;

    while( start <= text.size() )
    {
        const size_t      end = std::min( text.find( '|', start ), text.size() );
        const std::string field = text.substr( start, end - start );
        const size_t      equals = field.find( '=' );

        if( equals != std::string::npos )
            properties[field.substr( 0, equals )] = field.substr( equals + 1 );

        start = end + 1;
    }

    return properties;
}


constexpr double PI_CONSTANT = 3.14159265358979323846;


/// What Altium wants of a board it opens, which the files of Altium's own writing show: the invariants of the streams
void checkStreamStructure( const std::vector<uint8_t>& aBytes, BOARD& aBoard )
{
    ALTIUM_PCB_COMPOUND_FILE file( aBytes.data(), aBytes.size() );

    // The list of union names has one empty record: without it Altium stops at "Stream read error"
    {
        const std::vector<uint8_t> header = streamBytes( file, "UnionNames", "Header" );
        const std::vector<uint8_t> data = streamBytes( file, "UnionNames", "Data" );

        BOOST_REQUIRE_EQUAL( header.size(), 4u );
        BOOST_CHECK_EQUAL( u32At( header, 0 ), 1u );
        BOOST_CHECK( data == ( std::vector<uint8_t>{ 0, 0, 0, 0 } ) );
    }

    // Tracks: never on Multi-Layer, whose number is 74 and whose V7 identity is 0x0103000F, and as many as the header says
    {
        const std::vector<uint8_t> header = streamBytes( file, "Tracks6", "Header" );
        const std::vector<uint8_t> data = streamBytes( file, "Tracks6", "Data" );
        uint32_t                   count = 0;

        for( size_t at = 0; at < data.size(); count++ )
        {
            BOOST_REQUIRE_EQUAL( data[at], 4 );
            const uint32_t length = u32At( data, at + 1 );
            BOOST_REQUIRE_GE( length, 46u );
            BOOST_REQUIRE_LE( at + 5 + length, data.size() );

            BOOST_CHECK_NE( data[at + 5], 74 );
            BOOST_CHECK_NE( data[at + 5], 0 );
            BOOST_CHECK_NE( u32At( data, at + 5 + 41 ), 0x0103000Fu );

            at += 5 + length;
        }

        BOOST_CHECK_EQUAL( u32At( header, 0 ), count );
    }

    // 3D bodies: the properties, then the outline as a count and that many points of two doubles, to the last byte
    {
        const std::vector<uint8_t> header = streamBytes( file, "ComponentBodies6", "Header" );
        const std::vector<uint8_t> data = streamBytes( file, "ComponentBodies6", "Data" );
        uint32_t                   count = 0;

        for( size_t at = 0; at < data.size(); count++ )
        {
            BOOST_REQUIRE_EQUAL( data[at], 12 );
            const uint32_t length = u32At( data, at + 1 );
            const size_t   record = at + 5;
            BOOST_REQUIRE_LE( record + length, data.size() );

            BOOST_CHECK_EQUAL( data[record], 57 ); // the first mechanical layer, as every body of Altium's is
            const uint32_t propertyLength = u32At( data, record + 18 );
            const auto     properties = propertiesAt( data, record + 22, propertyLength );

            BOOST_CHECK( properties.count( "MODELID" ) );
            BOOST_CHECK( properties.count( "MODEL.NAME" ) );
            BOOST_CHECK_EQUAL( properties.at( "V7_LAYER" ), "MECHANICAL1" );
            BOOST_CHECK_EQUAL( properties.at( "SUBPOLYINDEX" ), "-1" );

            // the outline is the footprint's courtyard, or the rectangle of its box without one (#943)
            const size_t   outline = record + 22 + propertyLength;
            const uint32_t points = u32At( data, outline );
            BOOST_CHECK_GE( points, 3u );
            BOOST_CHECK_EQUAL( outline + 4 + 16 * static_cast<size_t>( points ), record + length );

            at = record + length;
        }

        BOOST_CHECK_EQUAL( u32At( header, 0 ), count );
    }

    // Rules: each record starts with the number of its kind, and the checks the compared designs switch off are off
    {
        static const std::map<std::string, uint32_t> numbers = {
            { "Clearance", 0 },           { "Width", 2 },
            { "RoutingVias", 11 },        { "SolderMaskExpansion", 13 },
            { "PasteMaskExpansion", 14 }, { "PolygonConnect", 20 },
            { "HoleSize", 42 },           { "HoleToHoleClearance", 52 },
            { "SilkToSilkClearance", 55 }
        };

        const std::vector<uint8_t> data = streamBytes( file, "Rules6", "Data" );
        int                        seen = 0;
        bool                       sawEdgeRule = false;
        bool                       sawSliverRule = false;

        for( size_t at = 0; at < data.size(); )
        {
            const uint32_t number = data[at] | ( data[at + 1] << 8 );
            const uint32_t length = u32At( data, at + 2 );
            const auto     properties = propertiesAt( data, at + 6, length );
            const auto     found = numbers.find( properties.at( "RULEKIND" ) );

            if( found != numbers.end() )
            {
                BOOST_CHECK_EQUAL( number, found->second );
                seen++;
            }

            if( properties.at( "RULEKIND" ) == "SilkToSilkClearance" )
                BOOST_CHECK_EQUAL( properties.at( "ENABLED" ), "FALSE" );

            // The clearance to the edge is the clearance of copper: it names copper and not "All"
            if( properties.at( "RULEKIND" ) == "BoardOutlineClearance" )
            {
                BOOST_CHECK( properties.at( "SCOPE1EXPRESSION" ).find( "IsPad" ) != std::string::npos );
                BOOST_CHECK( properties.at( "SCOPE1EXPRESSION" ).find( "OnLayer(" ) != std::string::npos );
                BOOST_CHECK_NE( properties.at( "SCOPE1EXPRESSION" ), "All" );
                sawEdgeRule = true;
            }

            if( properties.at( "RULEKIND" ) == "MinimumSolderMaskSliver" )
            {
                BOOST_CHECK_EQUAL( number, 53u );
                sawSliverRule = true;
            }

            at += 6 + length;
        }

        BOOST_CHECK_GE( seen, 6 );
        BOOST_CHECK( sawEdgeRule );
        BOOST_CHECK( sawSliverRule );
    }

    // The board record: the outline, the layer stack and the layer sets the tabs come from
    const std::vector<uint8_t> boardData = streamBytes( file, "Board6", "Data" );
    const auto                 board = propertiesAt( boardData, 4, u32At( boardData, 0 ) );

    // The board lies in the positive quadrant, as Altium's own boards do, with the sheet at its corner and the saved
    // view over it
    {
        BOOST_CHECK_GE( std::stod( board.at( "SHEETX" ) ), 0.0 );
        BOOST_CHECK_GE( std::stod( board.at( "SHEETY" ) ), 0.0 );
        BOOST_CHECK_GE( std::stod( board.at( "SHEETWIDTH" ) ), 10000.0 );
        BOOST_CHECK_GE( std::stod( board.at( "SHEETHEIGHT" ) ), 8000.0 );

        for( int i = 0; board.count( "VX" + std::to_string( i ) ); i++ )
        {
            BOOST_CHECK_GE( std::stod( board.at( "VX" + std::to_string( i ) ) ), 999.0 );
            BOOST_CHECK_GE( std::stod( board.at( "VY" + std::to_string( i ) ) ), 999.0 );
        }

        BOOST_CHECK_LT( std::stol( board.at( "VP.LX" ) ), std::stol( board.at( "VP.HX" ) ) );
        BOOST_CHECK_LT( std::stol( board.at( "VP.LY" ) ), std::stol( board.at( "VP.HY" ) ) );
    }

    {
        SHAPE_POLY_SET outlines;

        if( aBoard.GetBoardPolygonOutlines( outlines, false, nullptr, true ) && outlines.OutlineCount() > 0 )
        {
            const SHAPE_LINE_CHAIN& chain = outlines.COutline( 0 );

            // One vertex for each shape of the outline, and the closing one that repeats the first
            size_t count = 0;

            while( board.count( "VX" + std::to_string( count ) ) )
                count++;

            BOOST_REQUIRE_GE( count, 2u );
            BOOST_CHECK_EQUAL( count, static_cast<size_t>( chain.ShapeCount() ) + 1 );
            BOOST_CHECK_EQUAL( board.at( "VX0" ), board.at( "VX" + std::to_string( count - 1 ) ) );
            BOOST_CHECK_EQUAL( board.at( "VY0" ), board.at( "VY" + std::to_string( count - 1 ) ) );
            BOOST_CHECK_EQUAL( board.at( "KIND" + std::to_string( count - 1 ) ), "0" );

            // An arc ends where the vertex after it is: that is where Altium draws it to
            for( size_t i = 0; i + 1 < count; i++ )
            {
                const std::string at = std::to_string( i );

                if( board.at( "KIND" + at ) != "1" )
                    continue;

                const auto mil = [&]( const std::string& aKey )
                {
                    return std::stod( board.at( aKey ) );
                };
                const double radius = mil( "R" + at );
                const double start = std::stod( board.at( "SA" + at ) ) * PI_CONSTANT / 180.0;
                const double end = std::stod( board.at( "EA" + at ) ) * PI_CONSTANT / 180.0;
                const double nextX = mil( "VX" + std::to_string( i + 1 ) );
                const double nextY = mil( "VY" + std::to_string( i + 1 ) );

                auto distanceTo = [&]( double aAngle )
                {
                    return std::hypot( mil( "CX" + at ) + radius * std::cos( aAngle ) - nextX,
                                       mil( "CY" + at ) + radius * std::sin( aAngle ) - nextY );
                };

                const double vertexX = mil( "VX" + at );
                const double vertexY = mil( "VY" + at );
                const double startToVertex = std::hypot( mil( "CX" + at ) + radius * std::cos( start ) - vertexX,
                                                         mil( "CY" + at ) + radius * std::sin( start ) - vertexY );

                // The vertex is one end of the arc and the next vertex the other, within a thousandth of a mil
                BOOST_CHECK_SMALL(
                        std::min( startToVertex, std::hypot( mil( "CX" + at ) + radius * std::cos( end ) - vertexX,
                                                             mil( "CY" + at ) + radius * std::sin( end ) - vertexY ) ),
                        0.01 );
                BOOST_CHECK_SMALL( startToVertex < 0.01 ? distanceTo( end ) : distanceTo( start ), 0.01 );
            }

            // The region that is the board, in the name of the layer stack
            const std::vector<uint8_t> regionHeader = streamBytes( file, "BoardRegions", "Header" );
            const std::vector<uint8_t> regionData = streamBytes( file, "BoardRegions", "Data" );

            BOOST_CHECK_EQUAL( u32At( regionHeader, 0 ), 1u );
            BOOST_REQUIRE_GT( regionData.size(), 27u );
            BOOST_CHECK_EQUAL( regionData[0], 11 );
            BOOST_CHECK_EQUAL( regionData[5], 56 );

            const uint32_t propertyLength = u32At( regionData, 5 + 18 );
            const auto     properties = propertiesAt( regionData, 5 + 22, propertyLength );
            BOOST_CHECK_EQUAL( properties.at( "OBJECTKIND" ), "BoardRegion" );
            BOOST_CHECK_EQUAL( properties.at( "LAYERSTACKID" ), board.at( "V9_SUBSTACK0_ID" ) );

            const size_t points = 5 + 22 + propertyLength;
            BOOST_CHECK_EQUAL( u32At( regionData, points ), static_cast<uint32_t>( chain.PointCount() ) );
            BOOST_CHECK_EQUAL( points + 4 + 16 * static_cast<size_t>( chain.PointCount() ), regionData.size() );
        }
    }

    // The stack: the copper layers by identity, every cached layer once, and one toggle for each layer of the table
    BOOST_CHECK_EQUAL( board.at( "TOGGLELAYERS" ).size(), 82u );
    BOOST_CHECK_EQUAL( board.at( "LAYERSETSCOUNT" ), "5" );
    BOOST_CHECK( board.at( "LAYERSET1LAYERS" ).find( "TopLayer" ) != std::string::npos );
    BOOST_CHECK( board.at( "LAYERSET1LAYERS" ).find( "BottomLayer" ) != std::string::npos );
    BOOST_CHECK( board.at( "LAYERSET1LAYERS" ).find( "KeepOutLayer" ) != std::string::npos );

    std::map<std::string, std::string> stackLayerNames; // by LAYERID, as Altium lists them

    for( int i = 0; board.count( "V9_STACK_LAYER" + std::to_string( i ) + "_ID" ); i++ )
    {
        const std::string prefix = "V9_STACK_LAYER" + std::to_string( i ) + "_";
        stackLayerNames[board.at( prefix + "LAYERID" )] = board.at( prefix + "NAME" );
    }

    BOOST_CHECK( stackLayerNames.count( "16777217" ) ); // Top Layer
    BOOST_CHECK( stackLayerNames.count( "16842751" ) ); // Bottom Layer
    BOOST_CHECK( stackLayerNames.count( "16973830" ) ); // Top Overlay
    BOOST_CHECK( stackLayerNames.count( "17039361" ) ); // Dielectric 1
    BOOST_CHECK( board.count( "V9_CACHE_LAYER0_NAME" ) );

    // The older naming of the same stack, with the layers a V9 reader finds in the cache
    BOOST_CHECK( board.count( "LAYER_V8_0ID" ) );
    BOOST_CHECK_EQUAL( board.at( "LAYERSUBSTACK_V8_0ID" ), board.at( "V9_SUBSTACK0_ID" ) );
}

} // namespace


/// What Altium reads of the streams: the structure of the files it wrote itself, on the board of the tests
BOOST_AUTO_TEST_CASE( StreamStructure )
{
    std::unique_ptr<BOARD> board = syntheticBoard();

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    checkStreamStructure( bytes, *board );

    // Three bodies of the three models, each with the outline Altium's reader wants after the properties
    ALTIUM_PCB_COMPOUND_FILE file( bytes.data(), bytes.size() );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "ComponentBodies6", "Header" ), 0 ), 3u );
}


/// Altium names a board's pad and via library and its cache <Local> and gives each a GUID of its own; the writer wrote
/// zero GUIDs and no names, which Altium keeps on a save (#970)
BOOST_AUTO_TEST_CASE( PadViaLibraryAndCacheAreLocalWithGuidsOfTheirOwn )
{
    std::unique_ptr<BOARD>     board = syntheticBoard();
    const std::vector<uint8_t> bytes = ALTIUM_PCBDOC_WRITER().Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    std::vector<std::string> guids;

    for( const char* name : { "PadViaLibrary", "PadViaLibraryCache" } )
    {
        const std::vector<uint8_t> data = streamBytes( file, name, "Data" );
        const std::string          record( data.begin(), data.end() );
        const std::string          key = "|PADVIALIBRARY.LIBRARYID=";
        const size_t               at = record.find( key );

        BOOST_TEST_CONTEXT( name )
        {
            BOOST_REQUIRE( at != std::string::npos );
            BOOST_CHECK( record.find( "|PADVIALIBRARY.LIBRARYNAME=<Local>|" ) != std::string::npos );

            guids.push_back( record.substr( at + key.size(), 38 ) );
            BOOST_CHECK_EQUAL( guids.back().front(), '{' );
            BOOST_CHECK_EQUAL( guids.back().back(), '}' );
            BOOST_CHECK_NE( guids.back(), "{00000000-0000-0000-0000-000000000000}" );
        }
    }

    BOOST_CHECK_NE( guids[0], guids[1] );
}


/// A custom clearance rule between pads that lie against each other becomes a pad class and a rule that names it
BOOST_AUTO_TEST_CASE( PadClassRule )
{
    std::unique_ptr<BOARD> board = syntheticBoard();

    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_padclass" ) );
    board->SetFileName( path.GetFullPath() );

    wxFileName rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );

    {
        FILE* file = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
        BOOST_REQUIRE( file );
        const std::string text =
                "(version 1)\n(rule \"Altium Clearance Clearance_2\"\n    (constraint clearance (min 0.0005mm))\n"
                "    (condition \"((A.Reference == 'SP1' && A.Pad_Number == 'P1') || (A.Reference == 'SP1' && "
                "A.Pad_Number == 'P2')) && ((B.Reference == 'SP1' && B.Pad_Number == 'P1') || (B.Reference == 'SP1' && "
                "B.Pad_Number == 'P2'))\"))\n(rule \"Altium Width\"\n    (constraint track_width (min 0.5mm)))\n";
        fwrite( text.data(), 1, text.size(), file );
        fclose( file );
    }

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    wxRemoveFile( rulesPath.GetFullPath() );

    ALTIUM_PCB_COMPOUND_FILE file( bytes.data(), bytes.size() );

    // The class: kind 3, with the pads as "designator-pad number"
    {
        const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Classes6", "Data" } );
        BOOST_REQUIRE( entry );

        ALTIUM_BINARY_PARSER reader( file, entry );
        bool                 found = false;

        while( reader.GetRemainingBytes() >= 4 )
        {
            ACLASS6 record( reader );

            if( record.kind == ALTIUM_CLASS_KIND::PAD_CLASS )
            {
                found = true;
                BOOST_CHECK( record.name == wxS( "Clearance_2 pads" ) );
                BOOST_REQUIRE_EQUAL( record.names.size(), 2u );
                BOOST_CHECK( record.names[0] == wxS( "SP1-P1" ) );
                BOOST_CHECK( record.names[1] == wxS( "SP1-P2" ) );
            }
        }

        BOOST_CHECK( found );
    }

    // The rule: a clearance of a thousandth of a micron, between members of that class, ahead of the others
    {
        const std::vector<uint8_t> data = streamBytes( file, "Rules6", "Data" );
        bool                       found = false;

        for( size_t at = 0; at < data.size(); )
        {
            const uint32_t length = u32At( data, at + 2 );
            const auto     properties = propertiesAt( data, at + 6, length );

            if( properties.at( "SCOPE1EXPRESSION" ) == "InPadClass('Clearance_2 pads')" )
            {
                found = true;
                BOOST_CHECK_EQUAL( properties.at( "SCOPE2EXPRESSION" ), "InPadClass('Clearance_2 pads')" );
                BOOST_CHECK_EQUAL( properties.at( "RULEKIND" ), "Clearance" );
                BOOST_CHECK_EQUAL( properties.at( "PRIORITY" ), "1" );
                BOOST_CHECK_LT( std::stod( properties.at( "GAP" ) ), 0.05 ); // mil
            }

            at += 6 + length;
        }

        BOOST_CHECK( found );
    }
}


/// The outline is placed by its centerline, and the sheet and the saved view are the sheet's
BOOST_AUTO_TEST_CASE( OutlineSheetAndSavedView )
{
    std::unique_ptr<BOARD> board = syntheticBoard();

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    const std::vector<uint8_t> boardData = streamBytes( file, "Board6", "Data" );
    const auto                 properties = propertiesAt( boardData, 4, u32At( boardData, 0 ) );

    // The synthetic outline is 40 by 30 mm drawn with a line 0.1 mm wide: the lower left corner of its centerline is
    // at 1000 mil, not at 1000 mil less half the width of the line
    double lowestX = 1e9;
    double lowestY = 1e9;
    double highestX = -1e9;
    double highestY = -1e9;

    for( int i = 0; properties.count( "VX" + std::to_string( i ) ); i++ )
    {
        const double x = std::stod( properties.at( "VX" + std::to_string( i ) ) );
        const double y = std::stod( properties.at( "VY" + std::to_string( i ) ) );
        lowestX = std::min( lowestX, x );
        lowestY = std::min( lowestY, y );
        highestX = std::max( highestX, x );
        highestY = std::max( highestY, y );
    }

    BOOST_CHECK_SMALL( lowestX - 1000.0, 0.001 );
    BOOST_CHECK_SMALL( lowestY - 1000.0, 0.001 );
    BOOST_CHECK_CLOSE( highestX - lowestX, 40.0 / 0.0254, 0.001 );
    BOOST_CHECK_CLOSE( highestY - lowestY, 30.0 / 0.0254, 0.001 );

    // The region that is the board has the same corner
    {
        const std::vector<uint8_t> regionData = streamBytes( file, "BoardRegions", "Data" );
        const uint32_t             propertyLength = u32At( regionData, 5 + 18 );
        const size_t               points = 5 + 22 + propertyLength;
        const uint32_t             count = u32At( regionData, points );
        double                     regionLowestX = 1e9;
        double                     regionLowestY = 1e9;

        for( uint32_t i = 0; i < count; i++ )
        {
            double x;
            double y;
            std::memcpy( &x, &regionData[points + 4 + 16 * i], 8 );
            std::memcpy( &y, &regionData[points + 4 + 16 * i + 8], 8 );
            regionLowestX = std::min( regionLowestX, x / 10000.0 );
            regionLowestY = std::min( regionLowestY, y / 10000.0 );
        }

        BOOST_CHECK_SMALL( regionLowestX - 1000.0, 0.001 );
        BOOST_CHECK_SMALL( regionLowestY - 1000.0, 0.001 );
    }

    // The sheet is not shown or movable, as in Altium's own boards, and the saved view is all of it
    BOOST_CHECK_EQUAL( properties.at( "SHOWSHEET" ), "FALSE" );
    BOOST_CHECK_EQUAL( properties.at( "LOCKSHEET" ), "TRUE" );

    const double sheetLeft = std::stod( properties.at( "SHEETX" ) );
    const double sheetLow = std::stod( properties.at( "SHEETY" ) );
    const double sheetRight = sheetLeft + std::stod( properties.at( "SHEETWIDTH" ) );
    const double sheetHigh = sheetLow + std::stod( properties.at( "SHEETHEIGHT" ) );

    // The saved view is in tenths of a micro-inch
    const double viewLeft = std::stod( properties.at( "VP.LX" ) ) / 10000.0;
    const double viewRight = std::stod( properties.at( "VP.HX" ) ) / 10000.0;
    const double viewLow = std::stod( properties.at( "VP.LY" ) ) / 10000.0;
    const double viewHigh = std::stod( properties.at( "VP.HY" ) ) / 10000.0;

    BOOST_CHECK_LE( viewLeft, sheetLeft + 0.001 );
    BOOST_CHECK_LE( viewLow, sheetLow + 0.001 );
    BOOST_CHECK_GE( viewRight, sheetRight - 0.001 );
    BOOST_CHECK_GE( viewHigh, sheetHigh - 0.001 );

    // ... in the proportions of the 626 by 573 pixel window it is saved for, and no larger than it has to be
    BOOST_CHECK_CLOSE( ( viewRight - viewLeft ) / ( viewHigh - viewLow ), 626.0 / 573.0, 0.01 );
    BOOST_CHECK( viewRight - viewLeft < 1.001 * ( sheetRight - sheetLeft )
                 || viewHigh - viewLow < 1.001 * ( sheetHigh - sheetLow ) );
}


/// A fill that cuts the corner of the clearance around a pad by a tenth of a micron is drawn back to meet the rule
BOOST_AUTO_TEST_CASE( PourMeetsItsClearanceAfterConversion )
{
    constexpr int PAD_RADIUS = 500000; // 0.5 mm
    constexpr int CLEARANCE = 1000000; // 1.0 mm, a rule that is not a whole number of tenths of a micro-inch
    constexpr int KNOCKOUT_POINTS = 360;

    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    NETINFO_ITEM* pourNet = addNet( *board, wxS( "POUR" ) );
    NETINFO_ITEM* padNet = addNet( *board, wxS( "PAD" ) );

    auto edge = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( board.get(), SHAPE_T::SEGMENT );
        shape->SetLayer( Edge_Cuts );
        shape->SetStart( aStart );
        shape->SetEnd( aEnd );
        shape->SetWidth( 100000 );
        board->Add( shape );
    };

    edge( VECTOR2I( -10 * MM, -10 * MM ), VECTOR2I( 10 * MM, -10 * MM ) );
    edge( VECTOR2I( 10 * MM, -10 * MM ), VECTOR2I( 10 * MM, 10 * MM ) );
    edge( VECTOR2I( 10 * MM, 10 * MM ), VECTOR2I( -10 * MM, 10 * MM ) );
    edge( VECTOR2I( -10 * MM, 10 * MM ), VECTOR2I( -10 * MM, -10 * MM ) );

    FOOTPRINT* footprint = addFootprint( *board, wxS( "C1" ), wxS( "Round" ), VECTOR2I( 0, 0 ) );
    addPad( *footprint, wxS( "1" ), VECTOR2I( 0, 0 ), PAD_ATTRIB::SMD, PAD_SHAPE::CIRCLE,
            VECTOR2I( 2 * PAD_RADIUS, 2 * PAD_RADIUS ), padNet );

    ZONE* zone = new ZONE( board.get() );
    zone->SetLayerSet( LSET( { F_Cu } ) );
    zone->SetNet( pourNet );
    zone->SetLocalClearance( CLEARANCE );
    zone->Outline()->NewOutline();
    zone->Outline()->Append( -9 * MM, -9 * MM );
    zone->Outline()->Append( 9 * MM, -9 * MM );
    zone->Outline()->Append( 9 * MM, 9 * MM );
    zone->Outline()->Append( -9 * MM, 9 * MM );

    // The fill, with a knockout of the clearance made as KiCad's fill makes it: a polygon of the offset circle whose
    // vertices lie on the circle, so that each edge falls inside it by the sagitta of the chord (57 nm here, and up to
    // 104 nm in the boards this was measured on)
    const double   knockoutRadius = PAD_RADIUS + CLEARANCE;
    const double   sagitta = knockoutRadius * ( 1.0 - std::cos( M_PI / KNOCKOUT_POINTS ) );
    SHAPE_POLY_SET fill;
    fill.NewOutline();
    fill.Append( -9 * MM, -9 * MM );
    fill.Append( 9 * MM, -9 * MM );
    fill.Append( 9 * MM, 9 * MM );
    fill.Append( -9 * MM, 9 * MM );

    const int hole = fill.NewHole();

    for( int i = 0; i < KNOCKOUT_POINTS; i++ )
    {
        const double angle = 2.0 * M_PI * i / KNOCKOUT_POINTS;
        fill.Append( KiROUND( knockoutRadius * std::cos( angle ) ), KiROUND( knockoutRadius * std::sin( angle ) ), 0,
                     hole );
    }

    BOOST_CHECK_GT( sagitta, 50.0 );
    BOOST_CHECK_LT( sagitta, 104.0 );

    zone->SetFilledPolysList( F_Cu, fill );
    zone->SetIsFilled( true );
    zone->SetNeedRefill( false );
    board->Add( zone );

    // What the file says, read back as the board it is
    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_pour_clearance" ), nullptr, &back );

    const FOOTPRINT* backFootprint = back->Footprints().front();
    const VECTOR2I   center = backFootprint->Pads().front()->GetPosition();

    const ZONE* backZone = nullptr;

    for( const ZONE* candidate : back->Zones() )
    {
        if( !candidate->GetIsRuleArea() && candidate->HasFilledPolysForLayer( F_Cu ) )
            backZone = candidate;
    }

    BOOST_REQUIRE( backZone );

    // The gap is measured in what Altium measures it in, tenths of a micro-inch, so nothing here may be short of the
    // rule by more than one of them (2.54 nm); before the copper was drawn back it was short by 57 nm
    const double gap =
            std::sqrt( static_cast<double>( backZone->GetFilledPolysList( F_Cu )->SquaredDistance( center ) ) )
            - PAD_RADIUS;

    BOOST_CHECK_GE( gap, CLEARANCE - 2.54 );
    BOOST_CHECK_LT( gap, CLEARANCE + 500.0 ); // and the copper is not drawn back much further than it has to be
}


/// The layer of each region a board keeps in the stream of shape-based regions, in the order they were written
std::vector<int> regionLayers( const std::vector<uint8_t>& aBytes )
{
    ALTIUM_PCB_COMPOUND_FILE   file( aBytes.data(), aBytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "ShapeBasedRegions6", "Data" );
    std::vector<int>           layers;

    for( size_t at = 0; at < data.size(); )
    {
        BOOST_REQUIRE_EQUAL( data[at], 11 );
        const uint32_t length = u32At( data, at + 1 );
        BOOST_REQUIRE_LE( at + 5 + length, data.size() );
        layers.push_back( data[at + 5] );
        at += 5 + length;
    }

    return layers;
}


/// A square rule area on the layers given, with the restrictions given, on a board or in one of its footprints
ZONE* addRuleArea( BOARD& aBoard, FOOTPRINT* aFootprint, const LSET& aLayers, bool aKeepsEverythingOut,
                   const VECTOR2I& aCenter )
{
    ZONE* zone = new ZONE( aFootprint ? static_cast<BOARD_ITEM_CONTAINER*>( aFootprint ) : &aBoard );
    zone->SetIsRuleArea( true );
    zone->SetLayerSet( aLayers );
    zone->SetDoNotAllowTracks( true );
    zone->SetDoNotAllowVias( aKeepsEverythingOut );
    zone->SetDoNotAllowZoneFills( aKeepsEverythingOut );
    zone->SetDoNotAllowPads( aKeepsEverythingOut );
    zone->SetDoNotAllowFootprints( false );
    zone->Outline()->NewOutline();
    zone->Outline()->Append( aCenter.x - 2 * MM, aCenter.y - 2 * MM );
    zone->Outline()->Append( aCenter.x + 2 * MM, aCenter.y - 2 * MM );
    zone->Outline()->Append( aCenter.x + 2 * MM, aCenter.y + 2 * MM );
    zone->Outline()->Append( aCenter.x - 2 * MM, aCenter.y + 2 * MM );

    if( aFootprint )
        aFootprint->Add( zone );
    else
        aBoard.Add( zone );

    return zone;
}


/**
 * A rule area that keeps tracks, vias, pads and pours out of every copper layer is a region on the Keep-Out layer,
 * which Altium holds to no clearance; one that keeps out less, or only some layers, is a region on each copper layer
 * it covers, which Altium holds to the clearance rule against the copper beside it
 */
BOOST_AUTO_TEST_CASE( RuleAreasOnTheKeepOutLayer )
{
    constexpr int KEEP_OUT_LAYER = 56;

    for( const int copperLayers : { 2, 4 } )
    {
        std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
        board->SetCopperLayerCount( copperLayers );

        const VECTOR2I corners[4] = { VECTOR2I( -10 * MM, -10 * MM ), VECTOR2I( 50 * MM, -10 * MM ),
                                      VECTOR2I( 50 * MM, 20 * MM ), VECTOR2I( -10 * MM, 20 * MM ) };

        for( int i = 0; i < 4; i++ )
        {
            PCB_SHAPE* edge = new PCB_SHAPE( board.get(), SHAPE_T::SEGMENT );
            edge->SetLayer( Edge_Cuts );
            edge->SetStart( corners[i] );
            edge->SetEnd( corners[( i + 1 ) % 4] );
            edge->SetWidth( 100000 );
            board->Add( edge );
        }

        FOOTPRINT* footprint = addFootprint( *board, wxS( "U1" ), wxS( "Part" ), VECTOR2I( 10 * MM, 10 * MM ) );

        const LSET everyCopperLayer = LSET::AllCuMask( copperLayers );

        // On the board and in a footprint, on every copper layer
        addRuleArea( *board, nullptr, everyCopperLayer, true, VECTOR2I( 0, 0 ) );
        addRuleArea( *board, footprint, everyCopperLayer, true, VECTOR2I( 10 * MM, 10 * MM ) );

        // Only tracks kept out of every layer, and everything kept out of the outer layers, which are every layer on a
        // board of two and not on a board of four
        addRuleArea( *board, nullptr, everyCopperLayer, false, VECTOR2I( 20 * MM, 0 ) );
        addRuleArea( *board, nullptr, LSET( { F_Cu, B_Cu } ), true, VECTOR2I( 30 * MM, 0 ) );

        ALTIUM_PCBDOC_WRITER       writer;
        const std::vector<uint8_t> bytes = writer.Serialize( *board );
        const std::vector<int>     layers = regionLayers( bytes );

        const bool isOuterEveryLayer = copperLayers == 2;
        const int  expectedOnKeepOut = isOuterEveryLayer ? 3 : 2;
        int        onKeepOut = 0;

        for( int layer : layers )
            onKeepOut += layer == KEEP_OUT_LAYER;

        BOOST_CHECK_EQUAL( onKeepOut, expectedOnKeepOut );

        // The rest is one region on each copper layer an area covers: the tracks area on all of them, and the outer
        // area on its two where it does not keep out of every layer
        BOOST_CHECK_EQUAL( static_cast<int>( layers.size() ),
                           expectedOnKeepOut + copperLayers + ( isOuterEveryLayer ? 0 : 2 ) );

        // They read back as rule areas that keep out what they did
        std::unique_ptr<BOARD> back;
        roundTripBoard( *board, wxString::Format( wxS( "kictium_pcbdoc_keepout_%d" ), copperLayers ), nullptr, &back );

        int keepsEverythingOut = 0;
        int ruleAreas = 0;

        std::vector<const ZONE*> zones;

        for( const ZONE* zone : back->Zones() )
            zones.push_back( zone );

        for( const FOOTPRINT* backFootprint : back->Footprints() )
        {
            for( const ZONE* zone : backFootprint->Zones() )
                zones.push_back( zone );
        }

        for( const ZONE* zone : zones )
        {
            if( !zone->GetIsRuleArea() )
                continue;

            ruleAreas++;

            if( zone->GetDoNotAllowTracks() && zone->GetDoNotAllowVias() && zone->GetDoNotAllowZoneFills()
                && zone->GetDoNotAllowPads() )
            {
                keepsEverythingOut++;
            }
        }

        BOOST_CHECK_GE( keepsEverythingOut, 2 );
        BOOST_CHECK_GE( ruleAreas, 4 );
    }
}


/// The records of Fills6 and of the stream of shape-based regions, as the reader sees them
void readFillsAndRegions( const std::vector<uint8_t>& aBytes, std::vector<AFILL6>& aFills,
                          std::vector<AREGION6>& aRegions )
{
    ALTIUM_PCB_COMPOUND_FILE file( aBytes.data(), aBytes.size() );

    if( const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Fills6", "Data" } ) )
    {
        ALTIUM_BINARY_PARSER reader( file, entry );

        while( reader.GetRemainingBytes() >= 4 )
            aFills.emplace_back( reader );
    }

    if( const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "ShapeBasedRegions6", "Data" } ) )
    {
        ALTIUM_BINARY_PARSER reader( file, entry );

        while( reader.GetRemainingBytes() >= 4 )
            aRegions.emplace_back( reader, true );
    }
}


/// A rectangular board outline of 60 x 40 mm
void addRectangleOutline( BOARD& aBoard )
{
    const VECTOR2I corners[4] = { VECTOR2I( -10 * MM, -10 * MM ), VECTOR2I( 50 * MM, -10 * MM ),
                                  VECTOR2I( 50 * MM, 30 * MM ), VECTOR2I( -10 * MM, 30 * MM ) };

    for( int i = 0; i < 4; i++ )
    {
        PCB_SHAPE* edge = new PCB_SHAPE( &aBoard, SHAPE_T::SEGMENT );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( corners[i] );
        edge->SetEnd( corners[( i + 1 ) % 4] );
        edge->SetWidth( 100000 );
        aBoard.Add( edge );
    }
}


/// Copper that KiCad holds on a net as a graphic (a filled rectangle, a filled polygon) is a Fill or a Region of that
/// net in Altium, not copper of no net that shorts against every pad and via it covers
BOOST_AUTO_TEST_CASE( CopperGraphicsCarryTheirNet )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );
    NETINFO_ITEM* vcc = addNet( *board, wxS( "VCC" ) );

    auto addGraphic = [&]( SHAPE_T aShape, PCB_LAYER_ID aLayer, NETINFO_ITEM* aNet, const VECTOR2I& aAt )
    {
        PCB_SHAPE* shape = new PCB_SHAPE( board.get(), aShape );
        shape->SetLayer( aLayer );
        shape->SetFilled( true );
        shape->SetWidth( 0 );

        if( aShape == SHAPE_T::RECTANGLE )
        {
            shape->SetStart( aAt );
            shape->SetEnd( aAt + VECTOR2I( 5 * MM, 3 * MM ) );
        }
        else
        {
            shape->SetPolyPoints( { aAt, aAt + VECTOR2I( 5 * MM, 0 ), aAt + VECTOR2I( 5 * MM, 4 * MM ),
                                    aAt + VECTOR2I( 0, 6 * MM ) } );
        }

        if( aNet )
            shape->SetNet( aNet );

        board->Add( shape );
    };

    addGraphic( SHAPE_T::RECTANGLE, F_Cu, gnd, VECTOR2I( 0, 0 ) );
    addGraphic( SHAPE_T::RECTANGLE, F_Cu, nullptr, VECTOR2I( 10 * MM, 0 ) );
    addGraphic( SHAPE_T::POLY, B_Cu, vcc, VECTOR2I( 0, 10 * MM ) );
    addGraphic( SHAPE_T::POLY, B_Cu, nullptr, VECTOR2I( 10 * MM, 10 * MM ) );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );

    std::vector<AFILL6>   fills;
    std::vector<AREGION6> regions;
    readFillsAndRegions( bytes, fills, regions );

    BOOST_REQUIRE_EQUAL( fills.size(), 2u );
    BOOST_REQUIRE_EQUAL( regions.size(), 2u );

    // GND is the first net written, VCC the second; the graphics of no net stay of none
    std::multiset<int> fillNets;
    std::multiset<int> regionNets;

    for( const AFILL6& fill : fills )
        fillNets.insert( fill.net );

    for( const AREGION6& region : regions )
        regionNets.insert( region.net );

    BOOST_CHECK( fillNets == std::multiset<int>( { 0, 0xFFFF } ) );
    BOOST_CHECK( regionNets == std::multiset<int>( { 1, 0xFFFF } ) );
}


/// Every kind of KiCad dimension, written and read back. Altium reads the first byte of each Dimensions6 record as the
/// kind of dimension to make and faults when it is zero (an access violation in ADVPCB.DLL on loading), so the kinds
/// written are checked here; the two kinds Altium's reader has no counterpart for are counted losses, never records
BOOST_AUTO_TEST_CASE( DimensionKindsHaveTheirKindByte )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    PCB_DIM_ALIGNED* aligned = new PCB_DIM_ALIGNED( board.get(), PCB_DIM_ALIGNED_T );
    aligned->SetLayer( User_1 );
    aligned->SetStart( VECTOR2I( 5 * MM, 6 * MM ) );
    aligned->SetEnd( VECTOR2I( 15 * MM, 6 * MM ) );
    aligned->SetHeight( -2 * MM );
    board->Add( aligned );

    PCB_DIM_ORTHOGONAL* orthogonal = new PCB_DIM_ORTHOGONAL( board.get() );
    orthogonal->SetLayer( User_1 );
    orthogonal->SetStart( VECTOR2I( 5 * MM, 10 * MM ) );
    orthogonal->SetEnd( VECTOR2I( 12 * MM, 14 * MM ) );
    orthogonal->SetHeight( 2 * MM );
    board->Add( orthogonal );

    PCB_DIM_RADIAL* radial = new PCB_DIM_RADIAL( board.get() );
    radial->SetLayer( User_1 );
    radial->SetStart( VECTOR2I( 30 * MM, 20 * MM ) );
    radial->SetEnd( VECTOR2I( 32 * MM, 20 * MM ) );
    radial->SetTextPos( VECTOR2I( 34 * MM, 22 * MM ) );
    board->Add( radial );

    PCB_DIM_LEADER* leader = new PCB_DIM_LEADER( board.get() );
    leader->SetLayer( User_1 );
    leader->SetStart( VECTOR2I( 20 * MM, 20 * MM ) );
    leader->SetEnd( VECTOR2I( 24 * MM, 24 * MM ) );
    leader->SetTextPos( VECTOR2I( 25 * MM, 25 * MM ) );
    board->Add( leader );

    PCB_DIM_CENTER* center = new PCB_DIM_CENTER( board.get() );
    center->SetLayer( User_1 );
    center->SetStart( VECTOR2I( 30 * MM, 10 * MM ) );
    center->SetEnd( VECTOR2I( 33 * MM, 10 * MM ) );
    board->Add( center );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );

    // Records are a kind byte, a zero byte, a length and the properties, one after another
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "Dimensions6", "Data" );
    std::vector<int>           kinds;

    for( size_t at = 0; at + 6 <= data.size(); )
    {
        const uint32_t length = u32At( data, at + 2 );
        BOOST_REQUIRE_LE( at + 6 + length, data.size() );

        const std::string properties( data.begin() + at + 6, data.begin() + at + 6 + length );
        const size_t      kindAt = properties.find( "|DIMENSIONKIND=" );
        BOOST_REQUIRE( kindAt != std::string::npos );
        BOOST_CHECK_EQUAL( static_cast<int>( data[at] ), std::stoi( properties.substr( kindAt + 15 ) ) );
        BOOST_CHECK_EQUAL( static_cast<int>( data[at + 1] ), 0 );
        BOOST_CHECK( properties.find( "|REFERENCES_COUNT=" ) != std::string::npos );
        kinds.push_back( data[at] );
        at += 6 + length;
    }

    std::sort( kinds.begin(), kinds.end() );
    BOOST_CHECK( kinds == std::vector<int>( { 1, 3, 7 } ) );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "Dimensions6", "Header" ), 0 ), 3u );

    // The orthogonal and the leader dimension are counted, not written
    int lostDimensions = 0;

    for( const auto& [reason, count] : writer.GetLosses() )
    {
        if( reason == AltiumPcbLossText( ALTIUM_PCB_LOSS::ORTHOGONAL_OR_LEADER_DIMENSION ) )
            lostDimensions += count;
    }

    BOOST_CHECK_EQUAL( lostDimensions, 2 );

    // And the importer reads back the three that were written
    int readBack = 0;

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_dimensions" ), nullptr, &back );

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        if( dynamic_cast<const PCB_DIMENSION_BASE*>( item ) )
            readBack++;
    }

    BOOST_CHECK_EQUAL( readBack, 3 );
}


/// KiCad names the net of a pin nothing else joins "unconnected-(...)": two pads of one number on it are a net that
/// Altium wants joined by copper, and the original design has no net on either
BOOST_AUTO_TEST_CASE( UnconnectedPinsHaveNoNet )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );
    NETINFO_ITEM* unconnected = addNet( *board, wxS( "unconnected-(J1-PadSHLD)" ) );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );

    FOOTPRINT* footprint = addFootprint( *board, wxS( "J1" ), wxS( "Jack" ), VECTOR2I( 10 * MM, 10 * MM ) );
    addPad( *footprint, wxS( "SHLD" ), VECTOR2I( 10 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), unconnected );
    addPad( *footprint, wxS( "SHLD" ), VECTOR2I( 14 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), unconnected );
    addPad( *footprint, wxS( "1" ), VECTOR2I( 10 * MM, 14 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), gnd );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    // The net table holds GND alone
    const std::vector<uint8_t> nets = streamBytes( file, "Nets6", "Data" );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "Nets6", "Header" ), 0 ), 1u );
    BOOST_CHECK( std::search( nets.begin(), nets.end(), std::string( "unconnected" ).begin(),
                              std::string( "unconnected" ).end() )
                 == nets.end() );

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_unconnected" ), nullptr, &back );
    BOOST_REQUIRE_EQUAL( back->Footprints().size(), 1u );

    int padsWithoutNet = 0;
    int padsOnGround = 0;

    for( const PAD* pad : back->Footprints().front()->Pads() )
    {
        padsWithoutNet += pad->GetNetCode() == 0;
        padsOnGround += pad->GetNetname() == wxS( "GND" );
    }

    BOOST_CHECK_EQUAL( padsWithoutNet, 2 );
    BOOST_CHECK_EQUAL( padsOnGround, 1 );
}


/// A net which the schematic's export writes under another name has that name on the board too (#1349)
BOOST_AUTO_TEST_CASE( NetsTakeTheNamesOfTheSchematicsExport )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    NETINFO_ITEM* first = addNet( *board, wxS( "/LOC" ) );
    NETINFO_ITEM* second = addNet( *board, wxS( "/Loc" ) );

    FOOTPRINT* footprint = addFootprint( *board, wxS( "J1" ), wxS( "Jack" ), VECTOR2I( 10 * MM, 10 * MM ) );
    addPad( *footprint, wxS( "1" ), VECTOR2I( 10 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), first );
    addPad( *footprint, wxS( "2" ), VECTOR2I( 14 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), second );

    ALTIUM_BOARD_LINKS links;
    links.m_netNames[wxS( "/Loc" )] = wxS( "/Loc_2" );

    ALTIUM_PCBDOC_WRITER writer;
    writer.SetLinks( links );

    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> nets = streamBytes( file, "Nets6", "Data" );
    const std::string          table( nets.begin(), nets.end() );

    BOOST_CHECK( table.find( "NAME=/LOC" ) != std::string::npos );
    BOOST_CHECK( table.find( "NAME=/Loc_2" ) != std::string::npos );
}


/// Two nets of a board whose names differ in case alone are kept apart without a schematic too (#1349)
BOOST_AUTO_TEST_CASE( NetsWhichDifferInCaseAloneKeepApartOnABoard )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    FOOTPRINT* footprint = addFootprint( *board, wxS( "J1" ), wxS( "Jack" ), VECTOR2I( 10 * MM, 10 * MM ) );
    int        x = 10;

    // the board lists its nets by name, so "/NET" comes first and keeps its name; "/net_2" is taken by a net of it
    for( const wxString& name : { wxS( "/Net" ), wxS( "/NET" ), wxS( "/net_2" ) } )
    {
        addPad( *footprint, wxString::Format( wxS( "%d" ), x ), VECTOR2I( x * MM, 10 * MM ), PAD_ATTRIB::PTH,
                PAD_SHAPE::CIRCLE, VECTOR2I( 1600000, 1600000 ), addNet( *board, name ) );
        x += 4;
    }

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> nets = streamBytes( file, "Nets6", "Data" );
    const std::string          table( nets.begin(), nets.end() );

    BOOST_CHECK( table.find( "NAME=/NET" ) != std::string::npos );
    BOOST_CHECK( table.find( "NAME=/Net_3" ) != std::string::npos );
    BOOST_CHECK( table.find( "NAME=/net_2" ) != std::string::npos );
    BOOST_CHECK( std::ranges::any_of( writer.GetLosses(),
                                      []( const auto& aLoss )
                                      {
                                          return aLoss.first.StartsWith( wxS( "net /Net (written as /Net_3" ) );
                                      } ) );
}


/// A net's and a pad's name are saved with some characters escaped, and Altium takes what the file says for the name:
/// the board and the schematic must name a net alike (#1227)
BOOST_AUTO_TEST_CASE( EscapedNamesAreWrittenAsTheyRead )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    NETINFO_ITEM* escaped = addNet( *board, wxS( "VPP{slash}MCLR" ) );
    NETINFO_ITEM* kept = addNet( *board, wxS( "/a{slash}b" ) );
    NETINFO_ITEM* plain = addNet( *board, wxS( "/a/b" ) );

    FOOTPRINT* footprint = addFootprint( *board, wxS( "J1" ), wxS( "Jack" ), VECTOR2I( 10 * MM, 10 * MM ) );
    addPad( *footprint, wxS( "1{slash}2" ), VECTOR2I( 10 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), escaped );
    addPad( *footprint, wxS( "3" ), VECTOR2I( 14 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), kept );
    addPad( *footprint, wxS( "4" ), VECTOR2I( 18 * MM, 10 * MM ), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
            VECTOR2I( 1600000, 1600000 ), plain );

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_escaped" ), nullptr, &back );
    BOOST_REQUIRE_EQUAL( back->Footprints().size(), 1u );

    std::map<wxString, wxString> netOfPad;

    for( const PAD* pad : back->Footprints().front()->Pads() )
        netOfPad[pad->GetNumber()] = pad->GetNetname();

    // The file holds the plain name, which is read back as a schematic saves it (#1237)
    BOOST_CHECK_EQUAL( netOfPad[wxS( "1/2" )], wxS( "VPP{slash}MCLR" ) );

    // Where the plain name is another net's, the two stay two
    BOOST_CHECK_EQUAL( netOfPad[wxS( "3" )], wxS( "/a{slash}b" ) );
    BOOST_CHECK_EQUAL( netOfPad[wxS( "4" )], wxS( "/a/b" ) );
}


/// A rule area that only keeps the pour out is a polygon cutout (a region of kind 1), which the pours on its layer go
/// around; as a keep-out region it clashed with its own plane
BOOST_AUTO_TEST_CASE( PourOnlyRuleAreaIsAPolygonCutout )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 4 );
    addRectangleOutline( *board );

    ZONE* pourOnly = addRuleArea( *board, nullptr, LSET( { In1_Cu, In2_Cu } ), true, VECTOR2I( 0, 0 ) );
    pourOnly->SetDoNotAllowTracks( false );
    pourOnly->SetDoNotAllowVias( false );
    pourOnly->SetDoNotAllowPads( false );

    addRuleArea( *board, nullptr, LSET( { F_Cu } ), true, VECTOR2I( 20 * MM, 0 ) );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );

    std::vector<AFILL6>   fills;
    std::vector<AREGION6> regions;
    readFillsAndRegions( bytes, fills, regions );

    int cutouts = 0;
    int keepOuts = 0;

    for( const AREGION6& region : regions )
    {
        cutouts += region.kind == ALTIUM_REGION_KIND::POLYGON_CUTOUT && !region.is_keepout;
        keepOuts += region.is_keepout;
    }

    BOOST_CHECK_EQUAL( cutouts, 2 );
    BOOST_CHECK_EQUAL( keepOuts, 1 );

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_pourcutout" ), nullptr, &back );

    int pourOnlyAreas = 0;

    for( const ZONE* zone : back->Zones() )
    {
        if( zone->GetIsRuleArea() && zone->GetDoNotAllowZoneFills() && !zone->GetDoNotAllowTracks()
            && !zone->GetDoNotAllowVias() )
        {
            pourOnlyAreas++;
        }
    }

    BOOST_CHECK_GE( pourOnlyAreas, 1 );
}


/// KiCad's fill reaches a rule area, which it holds to no clearance, and Altium holds the keep-out of its Keep-Out layer
/// to the clearance rule against the pour beside it: the poured copper is written drawn back from the keep-out by the rule
BOOST_AUTO_TEST_CASE( PourStaysClearOfTheKeepOutLayer )
{
    constexpr int CLEARANCE = 1000000; // 1.0 mm

    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    NETINFO_ITEM* pourNet = addNet( *board, wxS( "POUR" ) );

    // A keep-out of everything on every layer, 4 mm square about the origin
    addRuleArea( *board, nullptr, LSET( { F_Cu, B_Cu } ), true, VECTOR2I( 0, 0 ) );

    ZONE* zone = new ZONE( board.get() );
    zone->SetLayerSet( LSET( { F_Cu } ) );
    zone->SetNet( pourNet );
    zone->SetLocalClearance( CLEARANCE );
    zone->Outline()->NewOutline();
    zone->Outline()->Append( -9 * MM, -9 * MM );
    zone->Outline()->Append( 9 * MM, -9 * MM );
    zone->Outline()->Append( 9 * MM, 9 * MM );
    zone->Outline()->Append( -9 * MM, 9 * MM );

    // The fill is KiCad's: the whole outline, with nothing taken out for the rule area
    SHAPE_POLY_SET fill( *zone->Outline() );
    zone->SetFilledPolysList( F_Cu, fill );
    zone->SetIsFilled( true );
    zone->SetNeedRefill( false );
    board->Add( zone );

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_pour_keepout" ), nullptr, &back );

    const ZONE* backZone = nullptr;

    for( const ZONE* candidate : back->Zones() )
    {
        if( !candidate->GetIsRuleArea() && candidate->HasFilledPolysForLayer( F_Cu ) )
            backZone = candidate;
    }

    BOOST_REQUIRE( backZone );

    const SHAPE_POLY_SET& poured = *backZone->GetFilledPolysList( F_Cu );

    // The file puts the board's origin elsewhere, as the board's own origin is not the page's: the pour was written
    // about the origin (its outline is 18 mm square about it), so its middle is where the origin has gone
    const VECTOR2I origin = poured.BBox().GetCenter();

    BOOST_CHECK_CLOSE( static_cast<double>( poured.BBox().GetWidth() ), 18.0 * MM, 0.01 );

    // The keep-out's edge at x = 2 mm and its corner at (2, 2) mm: the copper is a clearance away from both, less one
    // tenth of a micro-inch of Altium's measure
    for( const VECTOR2I& point : { VECTOR2I( 2 * MM, 0 ), VECTOR2I( 2 * MM, 2 * MM ), VECTOR2I( 0, -2 * MM ) } )
    {
        BOOST_CHECK_GE( std::sqrt( static_cast<double>( poured.SquaredDistance( origin + point ) ) ),
                        CLEARANCE - 2.54 );
    }

    // and away from the keep-out the pour is still there, up to the zone's own outline
    BOOST_CHECK( poured.Contains( origin + VECTOR2I( 8 * MM, 8 * MM ) ) );
    BOOST_CHECK( !poured.Contains( origin + VECTOR2I( 2500000, 0 ) ) );
}


// #1388: a rule area which keeps out the pour but not everything is written as a region on each of its copper layers,
// which Altium's clearance rule holds against the pour too: the pour of those layers is drawn back from it. An area
// that keeps out the pour alone is a polygon cutout, which the pour goes right up to
BOOST_AUTO_TEST_CASE( PourStaysClearOfARuleAreaWrittenAsACopperRegion )
{
    constexpr int CLEARANCE = 500000; // 0.5 mm

    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    NETINFO_ITEM* pourNet = addNet( *board, wxS( "POUR" ) );

    // 4 mm squares: on the top layer one that lets pads be, about (-5, 0), and one for the pour alone, about (5, 0)
    ZONE* padsAllowed = addRuleArea( *board, nullptr, LSET( { F_Cu } ), true, VECTOR2I( -5 * MM, 0 ) );
    padsAllowed->SetDoNotAllowPads( false );

    ZONE* pourOnly = addRuleArea( *board, nullptr, LSET( { F_Cu } ), true, VECTOR2I( 5 * MM, 0 ) );
    pourOnly->SetDoNotAllowTracks( false );
    pourOnly->SetDoNotAllowVias( false );
    pourOnly->SetDoNotAllowPads( false );

    for( PCB_LAYER_ID layer : { F_Cu, B_Cu } )
    {
        ZONE* zone = new ZONE( board.get() );
        zone->SetLayerSet( LSET( { layer } ) );
        zone->SetNet( pourNet );
        zone->SetLocalClearance( CLEARANCE );
        zone->Outline()->NewOutline();
        zone->Outline()->Append( -9 * MM, -9 * MM );
        zone->Outline()->Append( 9 * MM, -9 * MM );
        zone->Outline()->Append( 9 * MM, 9 * MM );
        zone->Outline()->Append( -9 * MM, 9 * MM );

        // The whole outline, with nothing taken out for the rule areas
        SHAPE_POLY_SET fill( *zone->Outline() );
        zone->SetFilledPolysList( layer, fill );
        zone->SetIsFilled( true );
        zone->SetNeedRefill( false );
        board->Add( zone );
    }

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_pour_region" ), nullptr, &back );

    const SHAPE_POLY_SET* top = nullptr;
    const SHAPE_POLY_SET* bottom = nullptr;

    for( const ZONE* candidate : back->Zones() )
    {
        if( candidate->GetIsRuleArea() )
            continue;

        if( candidate->HasFilledPolysForLayer( F_Cu ) )
            top = candidate->GetFilledPolysList( F_Cu ).get();

        if( candidate->HasFilledPolysForLayer( B_Cu ) )
            bottom = candidate->GetFilledPolysList( B_Cu ).get();
    }

    BOOST_REQUIRE( top && bottom );

    const VECTOR2I origin = bottom->BBox().GetCenter();

    // The area's edge at x = -3 mm and its corner at (-3, 2) mm
    for( const VECTOR2I& point : { VECTOR2I( -3 * MM, 0 ), VECTOR2I( -3 * MM, 2 * MM ), VECTOR2I( -5 * MM, -2 * MM ) } )
    {
        BOOST_CHECK_GE( std::sqrt( static_cast<double>( top->SquaredDistance( origin + point ) ) ), CLEARANCE - 2.54 );
    }

    // the pour-only area changes nothing, and neither does an area of the top layer on the bottom one
    BOOST_CHECK( top->Contains( origin + VECTOR2I( 5 * MM, 0 ) ) );
    BOOST_CHECK( bottom->Contains( origin + VECTOR2I( -3 * MM, 0 ) ) );
    BOOST_CHECK( bottom->Contains( origin + VECTOR2I( -5 * MM, 0 ) ) );
}


// #1231: KiCad's fill keeps the board's hole clearance from an unplated hole with no copper around it, and Altium holds
// the hole to its clearance rule against the pour: the poured copper is written drawn back from the hole by the rule
BOOST_AUTO_TEST_CASE( PourStaysClearOfAnUnplatedHole )
{
    constexpr int CLEARANCE = 500000;      // 0.5 mm
    constexpr int HOLE_CLEARANCE = 250000; // what KiCad's fill keeps
    constexpr int HOLE = 2 * MM;

    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    NETINFO_ITEM* pourNet = addNet( *board, wxS( "POUR" ) );
    FOOTPRINT*    footprint = addFootprint( *board, wxS( "H1" ), wxS( "Holes" ), VECTOR2I( 0, 0 ) );

    // A hole larger than its pad, one as large as its pad, and a slot
    const VECTOR2I larger( -4 * MM, 0 );
    const VECTOR2I equal( 4 * MM, 0 );
    const VECTOR2I slot( 0, 4 * MM );

    auto addHole = [&]( const VECTOR2I& aAt, const VECTOR2I& aDrill, const VECTOR2I& aPadSize )
    {
        const PAD_SHAPE shape = aDrill.x == aDrill.y ? PAD_SHAPE::CIRCLE : PAD_SHAPE::OVAL;
        PAD*            pad = addPad( *footprint, wxEmptyString, aAt, PAD_ATTRIB::NPTH, shape, aPadSize, nullptr );
        pad->SetDrillShape( aDrill.x == aDrill.y ? PAD_DRILL_SHAPE::CIRCLE : PAD_DRILL_SHAPE::OBLONG );
        pad->SetDrillSize( aDrill );
    };

    addHole( larger, VECTOR2I( HOLE, HOLE ), VECTOR2I( HOLE / 2, HOLE / 2 ) );
    addHole( equal, VECTOR2I( HOLE, HOLE ), VECTOR2I( HOLE, HOLE ) );
    addHole( slot, VECTOR2I( 2 * HOLE, HOLE ), VECTOR2I( HOLE / 2, HOLE / 2 ) );

    ZONE* zone = new ZONE( board.get() );
    zone->SetLayerSet( LSET( { F_Cu } ) );
    zone->SetNet( pourNet );
    zone->SetLocalClearance( CLEARANCE );
    zone->Outline()->NewOutline();
    zone->Outline()->Append( -9 * MM, -9 * MM );
    zone->Outline()->Append( 9 * MM, -9 * MM );
    zone->Outline()->Append( 9 * MM, 9 * MM );
    zone->Outline()->Append( -9 * MM, 9 * MM );

    SHAPE_POLY_SET fill( *zone->Outline() );
    SHAPE_POLY_SET knockouts;

    for( const PAD* pad : footprint->Pads() )
        pad->TransformHoleToPolygon( knockouts, HOLE_CLEARANCE, 1000, ERROR_OUTSIDE );

    fill.BooleanSubtract( knockouts );
    fill.Fracture();
    zone->SetFilledPolysList( F_Cu, fill );
    zone->SetIsFilled( true );
    zone->SetNeedRefill( false );
    board->Add( zone );

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_pour_unplated_hole" ), nullptr, &back );

    const ZONE* backZone = nullptr;

    for( const ZONE* candidate : back->Zones() )
    {
        if( !candidate->GetIsRuleArea() && candidate->HasFilledPolysForLayer( F_Cu ) )
            backZone = candidate;
    }

    BOOST_REQUIRE( backZone );

    SHAPE_POLY_SET poured = *backZone->GetFilledPolysList( F_Cu );
    poured.Unfracture();
    const VECTOR2I origin = poured.BBox().GetCenter();

    // Just inside the rule from each hole's edge there is no copper, just outside it there is
    for( const VECTOR2I& edge : { larger + VECTOR2I( 0, -HOLE / 2 ), equal + VECTOR2I( 0, -HOLE / 2 ),
                                  slot + VECTOR2I( HOLE, 0 ), slot + VECTOR2I( 0, HOLE / 2 ) } )
    {
        const bool     isRight = edge.x == slot.x + HOLE;
        const VECTOR2I away = isRight ? VECTOR2I( 1, 0 ) : VECTOR2I( 0, edge.y > slot.y ? 1 : -1 );

        BOOST_TEST_CONTEXT( "hole edge at " << edge.x << ", " << edge.y )
        {
            BOOST_CHECK( !poured.Contains( origin + edge + away * ( CLEARANCE - 1000 ) ) );
            BOOST_CHECK( poured.Contains( origin + edge + away * ( CLEARANCE + 10000 ) ) );
        }
    }
}


/// A clearance rule of a whole component (a star point, whose pads lie against each other on purpose) is written as
/// the rule of that component, so Altium holds the pads of the part to it and not to the board's clearance
namespace
{

static const std::string PLATED_ONLY = "Not (IsPad And (PadIsPlated = 'False'))";


/// The records of Rules6 and the losses of \a aBoard written with \a aRules as its custom rules
struct RULES_WRITTEN
{
    std::vector<std::map<std::string, std::string>> records;
    std::map<wxString, int>                         losses;

    /// The pad classes of Classes6, each name with its pads
    std::vector<std::pair<wxString, std::vector<wxString>>> padClasses;

    /// Every record of Classes6, as the importer takes them
    std::vector<ACLASS6> classes;

    /// The records of one kind, in the order of the file, which is the order of their priority
    std::vector<std::map<std::string, std::string>> Of( const std::string& aKind ) const
    {
        std::vector<std::map<std::string, std::string>> found;

        for( const auto& record : records )
        {
            if( record.at( "RULEKIND" ) == aKind )
                found.push_back( record );
        }

        return found;
    }

    /// The count of the losses whose sentence is that of \a aKind for the rule \a aName
    int Lost( ALTIUM_PCB_LOSS aKind, const wxString& aName ) const
    {
        auto found = losses.find( AltiumPcbLossText( aKind ) + wxS( ": " ) + aName );
        return found == losses.end() ? 0 : found->second;
    }
};


RULES_WRITTEN rulesWritten( BOARD& aBoard, const std::string& aRules )
{
    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_customrules" ) );
    aBoard.SetFileName( path.GetFullPath() );

    wxFileName rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );

    FILE* out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
    BOOST_REQUIRE( out );
    fwrite( aRules.data(), 1, aRules.size(), out );
    fclose( out );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( aBoard );
    wxRemoveFile( rulesPath.GetFullPath() );

    ALTIUM_PCB_COMPOUND_FILE file( bytes.data(), bytes.size() );
    RULES_WRITTEN            written;
    written.losses = writer.GetLosses();

    const std::vector<uint8_t> data = streamBytes( file, "Rules6", "Data" );

    for( size_t at = 0; at < data.size(); )
    {
        const uint32_t length = u32At( data, at + 2 );
        written.records.push_back( propertiesAt( data, at + 6, length ) );
        at += 6 + length;
    }

    if( const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Classes6", "Data" } ) )
    {
        ALTIUM_BINARY_PARSER reader( file, entry );

        while( reader.GetRemainingBytes() >= 4 )
        {
            ACLASS6 record( reader );
            written.classes.push_back( record );

            if( record.kind == ALTIUM_CLASS_KIND::PAD_CLASS )
                written.padClasses.emplace_back( record.name, record.names );
        }
    }

    return written;
}

} // namespace


/// A rule commented out in the file is no rule, and what is not written is named
BOOST_AUTO_TEST_CASE( CommentedRulesAreNotWrittenAndTheRestIsNamed )
{
    std::unique_ptr<BOARD> board = syntheticBoard();

    const RULES_WRITTEN written = rulesWritten( *board, "(version 1)\n"
                                                        "# (rule \"Off\"\n"
                                                        "#    (constraint clearance (min 0.05mm))\n"
                                                        "#    (condition \"A.Reference == 'MH1'\"))\n"
                                                        "(rule \"Length\" (constraint length (max 10mm)))\n"
                                                        "(rule \"Both\" (constraint clearance (min 0.3mm))\n"
                                                        "  (condition \"A.Width > 1mm\"))\n"
                                                        "(rule \"Outer\" (layer outer) "
                                                        "(constraint clearance (min 0.3mm)))\n" );

    for( const auto& record : written.records )
        BOOST_CHECK_NE( record.at( "SCOPE1EXPRESSION" ), "InComponent('MH1')" );

    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_CONSTRAINT, wxS( "Length" ) ), 1 );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION, wxS( "Both" ) ), 1 );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_ON_LAYERS, wxS( "Outer" ) ), 1 );
}


namespace
{

/// A board whose items the custom rules tell apart: two transistors of one footprint, a resistor, tracks on three nets
/// and a via, with a net class of its own and no smallest sizes, as a board imported from Altium has none that its rules
/// do not ask for
std::unique_ptr<BOARD> ruleBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    NETINFO_ITEM* vcc = addNet( *board, wxS( "VCC" ) );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );
    NETINFO_ITEM* signal = addNet( *board, wxS( "SIG" ) );

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
    settings.m_MinClearance = 0;
    settings.m_TrackMinWidth = 100000;
    settings.m_ViasMinSize = 400000;
    settings.m_MinThroughDrill = 200000;

    std::shared_ptr<NET_SETTINGS> netSettings = settings.m_NetSettings;
    std::shared_ptr<NETCLASS>     power = std::make_shared<NETCLASS>( wxS( "Power" ), false );
    power->SetClearance( 300000 );
    netSettings->SetNetclass( wxS( "Power" ), power );
    netSettings->SetNetclassPatternAssignment( wxS( "VCC" ), wxS( "Power" ) );
    netSettings->SetNetclassPatternAssignment( wxS( "GND" ), wxS( "Power" ) );
    netSettings->RecomputeEffectiveNetclasses();

    for( NETINFO_ITEM* net : { vcc, gnd, signal } )
        net->SetNetClass( netSettings->GetEffectiveNetClass( net->GetNetname() ) );

    auto part = [&]( const wxString& aReference, const wxString& aName, int aX, NETINFO_ITEM* aFirst,
                     NETINFO_ITEM* aSecond )
    {
        FOOTPRINT* footprint = addFootprint( *board, aReference, aName, VECTOR2I( aX, 5 * MM ) );
        addPad( *footprint, wxS( "1" ), VECTOR2I( aX, 5 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::RECTANGLE,
                VECTOR2I( 500000, 500000 ), aFirst );
        addPad( *footprint, wxS( "2" ), VECTOR2I( aX, 6 * MM ), PAD_ATTRIB::SMD, PAD_SHAPE::RECTANGLE,
                VECTOR2I( 500000, 500000 ), aSecond );
    };

    part( wxS( "Q1" ), wxS( "TO92" ), 5 * MM, vcc, signal );
    part( wxS( "Q2" ), wxS( "TO92" ), 10 * MM, gnd, signal );
    part( wxS( "R1" ), wxS( "R_0603" ), 15 * MM, vcc, gnd );

    int length = 1 * MM;

    for( NETINFO_ITEM* net : { vcc, gnd, signal } )
    {
        PCB_TRACK* track = new PCB_TRACK( board.get() );
        track->SetLayer( F_Cu );
        track->SetStart( VECTOR2I( 2 * MM, 10 * MM + length ) );
        track->SetEnd( VECTOR2I( 2 * MM + length, 10 * MM + length ) );
        track->SetWidth( 250000 );
        track->SetNet( net );
        board->Add( track );
        length += 1 * MM;
    }

    PCB_VIA* via = new PCB_VIA( board.get() );
    via->SetPosition( VECTOR2I( 25 * MM, 12 * MM ) );
    via->SetWidth( PADSTACK::ALL_LAYERS, 600000 );
    via->SetDrill( 300000 );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetNet( signal );
    board->Add( via );

    ZONE* zone = new ZONE( board.get() );
    zone->SetLayer( B_Cu );
    zone->SetNet( gnd );

    for( const VECTOR2I& corner :
         { VECTOR2I( 0, 0 ), VECTOR2I( 30 * MM, 0 ), VECTOR2I( 30 * MM, 20 * MM ), VECTOR2I( 0, 20 * MM ) } )
    {
        zone->AppendCorner( corner, -1 );
    }

    board->Add( zone );

    for( const auto& [from, to] : std::vector<std::pair<VECTOR2I, VECTOR2I>>{ { { 0, 0 }, { 30 * MM, 0 } },
                                                                              { { 30 * MM, 0 }, { 30 * MM, 20 * MM } },
                                                                              { { 30 * MM, 20 * MM }, { 0, 20 * MM } },
                                                                              { { 0, 20 * MM }, { 0, 0 } } } )
    {
        PCB_SHAPE* edge = new PCB_SHAPE( board.get(), SHAPE_T::SEGMENT );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( from );
        edge->SetEnd( to );
        board->Add( edge );
    }

    return board;
}


/// The items of a board by names that are the same before and after a round trip
std::map<std::string, BOARD_ITEM*> namedItems( BOARD& aBoard )
{
    std::map<std::string, BOARD_ITEM*> items;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
            items[std::string( ( footprint->GetReference() + wxS( "-" ) + pad->GetNumber() ).utf8_str() )] = pad;
    }

    for( PCB_TRACK* track : aBoard.Tracks() )
    {
        const std::string what = track->Type() == PCB_VIA_T ? "via " : "track ";
        items[what + std::string( track->GetNetname().utf8_str() )] = track;
    }

    for( ZONE* zone : aBoard.Zones() )
        items["zone " + std::string( zone->GetNetname().utf8_str() )] = zone;

    return items;
}


/// What DRC holds each item, and each pair of them, to under the rules in \a aRules
std::map<std::string, int> appliedRules( BOARD& aBoard, const std::string& aRules,
                                         const std::vector<DRC_CONSTRAINT_T>& aTypes )
{
    const wxFileName path( wxFileName::GetTempDir(), wxS( "kictium_rules_applied.kicad_dru" ) );

    FILE* out = wxFopen( path.GetFullPath(), wxS( "wb" ) );
    BOOST_REQUIRE( out );
    fwrite( aRules.data(), 1, aRules.size(), out );
    fclose( out );

    aBoard.BuildConnectivity();
    DRC_ENGINE engine( &aBoard, &aBoard.GetDesignSettings() );
    engine.InitEngine( path );
    wxRemoveFile( path.GetFullPath() );

    const std::map<std::string, BOARD_ITEM*> items = namedItems( aBoard );
    std::map<std::string, int>               applied;

    auto value = [&]( const DRC_CONSTRAINT& aConstraint, const std::string& aKey )
    {
        const MINOPTMAX<int>& v = aConstraint.GetValue();

        if( aConstraint.m_Type == ZONE_CONNECTION_CONSTRAINT )
            applied[aKey] = static_cast<int>( aConstraint.m_ZoneConnection );
        else if( aConstraint.m_Type == THERMAL_SPOKE_WIDTH_CONSTRAINT )
            applied[aKey] = v.HasOpt() ? v.Opt() : -1;
        else
        {
            applied[aKey + " min"] = v.HasMin() ? v.Min() : 0;

            // Altium has no smallest or largest where the board has none: the file writes its largest value for none
            if( v.HasMax() && v.Max() < 200 * MM )
                applied[aKey + " max"] = v.Max();
        }
    };

    for( DRC_CONSTRAINT_T type : aTypes )
    {
        const bool isUnary = type == TRACK_WIDTH_CONSTRAINT || type == VIA_DIAMETER_CONSTRAINT
                             || type == HOLE_SIZE_CONSTRAINT || type == ANNULAR_WIDTH_CONSTRAINT
                             || type == SOLDER_MASK_EXPANSION_CONSTRAINT || type == SOLDER_PASTE_ABS_MARGIN_CONSTRAINT;

        for( const auto& [name, item] : items )
        {
            const std::string key = std::to_string( type ) + " " + name;

            if( isUnary )
            {
                const bool isTrack = name.rfind( "track", 0 ) == 0;
                const bool isVia = name.rfind( "via", 0 ) == 0;

                bool isOfKind = type == TRACK_WIDTH_CONSTRAINT ? isTrack : isVia;

                if( type == SOLDER_MASK_EXPANSION_CONSTRAINT || type == SOLDER_PASTE_ABS_MARGIN_CONSTRAINT )
                    isOfKind = item->Type() == PCB_PAD_T;

                if( isOfKind )
                    value( engine.EvalRules( type, item, nullptr, item->GetLayer() ), key );

                continue;
            }

            for( const auto& [otherName, other] : items )
            {
                if( name < otherName )
                    value( engine.EvalRules( type, item, other, F_Cu ), key + " / " + otherName );
            }
        }
    }

    return applied;
}


/// Checks that the rules apply to the same items of \a aBoard after a round trip through the Altium writer and importer
void checkRulesSurvive( BOARD& aBoard, const std::string& aRules, const std::vector<DRC_CONSTRAINT_T>& aTypes )
{
    const std::map<std::string, int> before = appliedRules( aBoard, aRules, aTypes );

    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_rulestrip" ) );
    aBoard.SetFileName( path.GetFullPath() );

    wxFileName rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );

    FILE* out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
    BOOST_REQUIRE( out );
    fwrite( aRules.data(), 1, aRules.size(), out );
    fclose( out );

    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), aBoard );
    wxRemoveFile( rulesPath.GetFullPath() );

    for( const auto& [reason, count] : writer.GetLosses() )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "custom" ) ), reason );

    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    wxRemoveFile( path.GetFullPath() );
    BOOST_REQUIRE( back );

    const std::map<std::string, int> after =
            appliedRules( *back, std::string( plugin.GetImportedDesignRules().utf8_str() ), aTypes );

    BOOST_REQUIRE_GT( before.size(), 3u );

    for( const auto& [key, expected] : before )
    {
        BOOST_TEST_CONTEXT( key )
        {
            auto found = after.find( key );
            BOOST_REQUIRE( found != after.end() );
            BOOST_CHECK_LE( std::abs( found->second - expected ), LENGTH_TOLERANCE );
        }
    }
}

} // namespace


/// A scoped clearance of each kind the importer writes, with the higher priority last in the file, goes to Altium and
/// back and applies to the same pairs
BOOST_AUTO_TEST_CASE( ScopedClearancesSurviveTheRoundTrip )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const std::string rules =
            "(version 1)\n"
            "(rule \"net\" (constraint clearance (min 0.5mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"class\" (constraint clearance (min 0.4mm)) (condition \"A.hasNetclass('Power')\"))\n"
            "(rule \"footprint\" (constraint clearance (min 0.1mm))\n"
            "  (condition \"A.Library_Link == '*:TO92' && B.Library_Link == '*:TO92'\"))\n"
            "(rule \"part and type\" (constraint clearance (min 0.15mm))\n"
            "  (condition \"A.Reference == 'R1' && A.Type == 'Pad'\"))\n"
            "(rule \"not\" (constraint clearance (min 0.25mm))\n"
            "  (condition \"A.Type == 'Track' && !(A.NetName == 'SIG') && B.Type == 'Via'\"))\n"
            "(rule \"either\" (constraint clearance (min 0.35mm))\n"
            "  (condition \"(A.Reference == 'Q2' || A.NetName == 'VCC') && B.Type == 'Zone'\"))\n"
            "(rule \"star\" (constraint clearance (min -1mm))\n"
            "  (condition \"A.Reference == 'Q1' && B.Reference == 'Q1'\"))\n";

    checkRulesSurvive( *board, rules, { CLEARANCE_CONSTRAINT } );

    const RULES_WRITTEN written = rulesWritten( *board, rules );

    std::vector<std::string> scopes;

    for( const auto& record : written.Of( "Clearance" ) )
        scopes.push_back( record.at( "SCOPE1EXPRESSION" ) + " | " + record.at( "SCOPE2EXPRESSION" ) );

    // The highest priority, the last of the file, comes first; the general rules and net classes after
    const std::vector<std::string> expected = {
        "InComponent('Q2') Or InNet('VCC') | InPolygon",
        "(IsTrack Or IsArc) And Not InNet('SIG') | IsVia",
        "InComponent('R1') And IsPad | All",
        "HasFootprint('TO92') | HasFootprint('TO92')",
        "InNetClass('Power') | All",
        "InNet('SIG') | All",
        "InPolygon | All",
        "All | All",
    };
    BOOST_CHECK_EQUAL_COLLECTIONS( scopes.begin(), scopes.end(), expected.begin(), expected.end() );

    BOOST_REQUIRE_EQUAL( written.Of( "ShortCircuit" ).size(), 2u );
    BOOST_CHECK_EQUAL( written.Of( "ShortCircuit" )[0].at( "SCOPE1EXPRESSION" ), "InComponent('Q1')" );
    BOOST_CHECK_EQUAL( written.Of( "ShortCircuit" )[0].at( "ALLOWED" ), "TRUE" );
}


/// Track widths by net and net class go back as width rules, and a rule that leaves a limit to another is named
BOOST_AUTO_TEST_CASE( ScopedTrackWidthsSurviveTheRoundTrip )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const std::string rules = "(version 1)\n"
                              "(rule \"class\" (constraint track_width (min 0.3mm) (opt 0.4mm) (max 2mm))\n"
                              "  (condition \"A.hasNetclass('Power')\"))\n"
                              "(rule \"net\" (constraint track_width (min 0.5mm) (opt 0.6mm) (max 1mm))\n"
                              "  (condition \"A.NetName == 'VCC'\"))\n";

    checkRulesSurvive( *board, rules, { TRACK_WIDTH_CONSTRAINT } );

    const RULES_WRITTEN written = rulesWritten( *board, rules
                                                                + "(rule \"part\" (constraint track_width (max 3mm))\n"
                                                                  "  (condition \"A.NetName == 'SIG'\"))\n" );

    std::vector<std::string> scopes;

    for( const auto& record : written.Of( "Width" ) )
        scopes.push_back( record.at( "SCOPE1EXPRESSION" ) );

    const std::vector<std::string> expected = { "InNet('VCC')", "InNetClass('Power')", "All" };
    BOOST_CHECK_EQUAL_COLLECTIONS( scopes.begin(), scopes.end(), expected.begin(), expected.end() );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE, wxS( "part" ) ), 1 );
}


/// A via rule keeps the hole sizes of the same vias, and hole, hole to hole and annular ring rules go back as theirs
BOOST_AUTO_TEST_CASE( ViaAndHoleRulesSurviveTheRoundTrip )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const std::string rules =
            "(version 1)\n"
            "(rule \"hole\" (constraint hole_size (min 0.25mm) (max 2mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"holes\" (constraint hole_to_hole (min 0.45mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"ring\" (constraint annular_width (min 0.2mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"via\" (constraint via_diameter (min 0.5mm) (opt 0.6mm) (max 1mm))\n"
            "  (condition \"A.Type == 'Via' && A.NetName == 'SIG'\"))\n"
            "(rule \"via hole\" (constraint hole_size (min 0.3mm) (opt 0.35mm) (max 0.6mm))\n"
            "  (condition \"A.Type == 'Via' && A.NetName == 'SIG'\"))\n";

    checkRulesSurvive(
            *board, rules,
            { VIA_DIAMETER_CONSTRAINT, HOLE_SIZE_CONSTRAINT, HOLE_TO_HOLE_CONSTRAINT, ANNULAR_WIDTH_CONSTRAINT } );

    const RULES_WRITTEN written = rulesWritten( *board, rules );

    BOOST_REQUIRE_EQUAL( written.Of( "RoutingVias" ).size(), 2u );
    const auto via = written.Of( "RoutingVias" ).front();
    BOOST_CHECK_EQUAL( via.at( "SCOPE1EXPRESSION" ), "InNet('SIG')" );
    BOOST_CHECK_LT( std::abs( std::stod( via.at( "MAXHOLEWIDTH" ) ) - 0.6 / 0.0254 ), 0.01 );

    // The hole size the via rule took is not written a second time
    BOOST_CHECK_EQUAL( written.Of( "HoleSize" ).size(), 2u );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" ).size(), 2u );
    BOOST_CHECK_EQUAL( written.Of( "HoleToHoleClearance" ).size(), 2u );
}


/// Courtyard, board edge, mask, paste, sliver and silk rules go back as theirs
BOOST_AUTO_TEST_CASE( OtherRulesSurviveTheRoundTrip )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const std::string rules =
            "(version 1)\n"
            "(rule \"courtyard\" (constraint courtyard_clearance (min 0.3mm)) (condition \"A.Reference == 'R1'\"))\n"
            "(rule \"edge\" (constraint edge_clearance (min 0.4mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"mask\" (constraint solder_mask_expansion (opt 0.07mm)) (condition \"A.Reference == 'Q1'\"))\n"
            "(rule \"paste\" (constraint solder_paste_abs_margin (opt -0.02mm)) (condition \"A.Reference == 'Q1'\"))\n"
            "(rule \"sliver\" (constraint solder_mask_sliver (min 0.11mm)))\n"
            "(rule \"silk\" (constraint silk_clearance (min 0.12mm))\n"
            "  (condition \"(A.Layer == 'F.SilkS' || A.Layer == 'B.SilkS') && (B.Layer == 'F.SilkS' || "
            "B.Layer == 'B.SilkS')\"))\n"
            "(rule \"silk to pad\" (constraint silk_clearance (min 0.13mm))\n"
            "  (condition \"(A.Layer == 'F.SilkS' || A.Layer == 'B.SilkS') && B.Type == 'Pad'\"))\n";

    checkRulesSurvive( *board, rules,
                       { COURTYARD_CLEARANCE_CONSTRAINT, EDGE_CLEARANCE_CONSTRAINT, SOLDER_MASK_EXPANSION_CONSTRAINT,
                         SOLDER_PASTE_ABS_MARGIN_CONSTRAINT, SOLDER_MASK_SLIVER_CONSTRAINT,
                         SILK_CLEARANCE_CONSTRAINT } );

    const RULES_WRITTEN written = rulesWritten( *board, rules );

    BOOST_CHECK_EQUAL( written.Of( "ComponentClearance" ).front().at( "SCOPE1EXPRESSION" ), "InComponent('R1')" );
    BOOST_CHECK_EQUAL( written.Of( "ComponentClearance" ).front().at( "ENABLED" ), "TRUE" );
    BOOST_CHECK_EQUAL( written.Of( "SolderMaskExpansion" ).front().at( "SCOPE1EXPRESSION" ), "InComponent('Q1')" );
    BOOST_CHECK_EQUAL( written.Of( "PasteMaskExpansion" ).front().at( "SCOPE1EXPRESSION" ), "InComponent('Q1')" );
    BOOST_CHECK(
            written.Of( "BoardOutlineClearance" ).front().at( "SCOPE1EXPRESSION" ).starts_with( "InNet('SIG') And " ) );

    // A rule for every object takes the place of the general one
    BOOST_CHECK_EQUAL( written.Of( "MinimumSolderMaskSliver" ).size(), 1u );
}


/// Zone connections go back as polygon connect rules, a polygon's test on the polygon's side
BOOST_AUTO_TEST_CASE( PolygonConnectRulesSurviveTheRoundTrip )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const std::string rules =
            "(version 1)\n"
            "(rule \"all\" (constraint zone_connection thermal_reliefs)\n"
            "  (constraint thermal_relief_gap (min 0.3mm)) (constraint thermal_spoke_width (opt 0.4mm)))\n"
            "(rule \"via\" (constraint zone_connection solid) (condition \"A.Type == 'Via'\"))\n"
            "(rule \"part\" (constraint zone_connection none)\n"
            "  (condition \"A.Reference == 'R1' && B.Type == 'Zone'\"))\n";

    checkRulesSurvive( *board, rules,
                       { ZONE_CONNECTION_CONSTRAINT, THERMAL_RELIEF_GAP_CONSTRAINT, THERMAL_SPOKE_WIDTH_CONSTRAINT } );

    const RULES_WRITTEN      written = rulesWritten( *board, rules );
    std::vector<std::string> scopes;

    for( const auto& record : written.Of( "PolygonConnect" ) )
        scopes.push_back( record.at( "SCOPE1EXPRESSION" ) + " | " + record.at( "SCOPE2EXPRESSION" ) );

    const std::vector<std::string> expected = { "InComponent('R1') | InPolygon", "IsVia | All", "All | All" };
    BOOST_CHECK_EQUAL_COLLECTIONS( scopes.begin(), scopes.end(), expected.begin(), expected.end() );
}


namespace
{

/// What one constraint of one rule of a rules file says, as text that two files of one meaning share
std::vector<std::string> ruleStatements( const wxString& aRules )
{
    std::vector<std::shared_ptr<DRC_RULE>> rules;

    if( !aRules.IsEmpty() )
        DRC_RULES_PARSER( aRules, wxS( "rules" ) ).Parse( rules, nullptr );

    std::vector<std::string> statements;

    for( const std::shared_ptr<DRC_RULE>& rule : rules )
    {
        for( const DRC_CONSTRAINT& constraint : rule->m_Constraints )
        {
            const MINOPTMAX<int>& value = constraint.GetValue();
            std::ostringstream    text;
            text << constraint.m_Type;

            // Rounded to a micron, which is finer than Altium's lengths are told apart
            for( int v : { value.HasMin() ? value.Min() : -1, value.HasOpt() ? value.Opt() : -1,
                           value.HasMax() ? value.Max() : -1 } )
            {
                text << " " << ( v >= 200 * MM ? -1 : ( v + 500 ) / 1000 );
            }

            text << " " << static_cast<int>( constraint.m_ZoneConnection ) << " " << rule->m_LayerSource.utf8_str()
                 << " | " << ( rule->m_Condition ? rule->m_Condition->GetExpression().utf8_str().data() : "" ) << " | "
                 << rule->m_Name.utf8_str();
            statements.push_back( text.str() );
        }
    }

    return statements;
}


struct RULES_KEPT
{
    int                        m_rules = 0; ///< enabled rules the import gave
    int                        m_same = 0;  ///< those the second import gives the same
    std::map<std::string, int> m_lost;      ///< the writer's reasons, the rules' names taken off
    std::vector<std::string>   m_unmatched; ///< statements of the first import that the second lacks
};


/// Import \a aPath, write it, import the result, and compare the rules of the two imports
RULES_KEPT rulesKept( const wxString& aPath )
{
    RULES_KEPT             kept;
    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> board = plugin.LoadBoard( aPath, nullptr );
    BOOST_REQUIRE( board );
    const wxString first = plugin.GetImportedDesignRules();

    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_ruleskept" ) );
    board->SetFileName( path.GetFullPath() );
    wxFileName rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );

    {
        FILE* out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
        BOOST_REQUIRE( out );
        const std::string text( first.utf8_str() );
        fwrite( text.data(), 1, text.size(), out );
        fclose( out );
    }

    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), *board );
    wxRemoveFile( rulesPath.GetFullPath() );

    for( const auto& [reason, count] : writer.GetLosses() )
    {
        if( reason.StartsWith( wxS( "custom" ) ) )
            kept.m_lost[std::string( reason.BeforeFirst( ':' ).utf8_str() )] += count;
    }

    PCB_IO_ALTIUM_DESIGNER secondPlugin;
    std::unique_ptr<BOARD> back = secondPlugin.LoadBoard( path.GetFullPath(), nullptr );
    wxRemoveFile( path.GetFullPath() );
    BOOST_REQUIRE( back );

    // The names number the rules of one file, so they are not compared
    auto withoutName = []( const std::string& aStatement )
    {
        return aStatement.substr( 0, aStatement.rfind( " | " ) );
    };

    std::multiset<std::string> second;

    for( const std::string& statement : ruleStatements( secondPlugin.GetImportedDesignRules() ) )
        second.insert( withoutName( statement ) );

    for( const std::string& statement : ruleStatements( first ) )
    {
        kept.m_rules++;

        if( auto found = second.find( withoutName( statement ) ); found != second.end() )
        {
            kept.m_same++;
            second.erase( found );
        }
        else
        {
            kept.m_unmatched.push_back( statement );
        }
    }

    return kept;
}

} // namespace


/// The rules of boards Altium wrote are the same after an import, an export and a second import
BOOST_AUTO_TEST_CASE( RulesOfAltiumBoardsSurviveTheExport )
{
    wxString directory = wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() ) + wxS( "plugins/altium" );

    // Boards of one's own may be measured the same way; counts alone are printed
    wxString   own;
    const bool isOwn = wxGetEnv( wxS( "KICTIUM_ALTIUM_RULES_DIR" ), &own );

    wxArrayString files;
    wxDir::GetAllFiles( isOwn ? own : directory, &files, wxS( "*.PcbDoc" ) );
    files.Sort();
    BOOST_REQUIRE( !files.IsEmpty() );

    int rules = 0;
    int same = 0;

    for( const wxString& file : files )
    {
        const RULES_KEPT kept = rulesKept( file );
        rules += kept.m_rules;
        same += kept.m_same;

        if( kept.m_rules == 0 )
            continue;

        // Altium's plane rules name layers, which the file writes as signal layers, and its differential pair rules
        // name pairs, which the file does not hold; the writer names both
        for( const std::string& statement : kept.m_unmatched )
        {
            BOOST_CHECK_MESSAGE( isOwn || statement.find( "| Altium Plane" ) != std::string::npos
                                         || statement.find( "| Altium DiffPair" ) != std::string::npos,
                                 statement );
        }

        BOOST_CHECK( isOwn || kept.m_unmatched.empty() || !kept.m_lost.empty() );

        std::cout << "rules of "
                  << ( isOwn ? std::string( "a board" ) : std::string( wxFileName( file ).GetName().utf8_str() ) )
                  << ": " << kept.m_same << " of " << kept.m_rules << " the same" << std::endl;

        for( const auto& [reason, count] : kept.m_lost )
            std::cout << "    not written: " << reason << ": " << count << std::endl;

        if( std::getenv( "KICTIUM_ALTIUM_RULES_SHOW" ) )
        {
            for( const std::string& statement : kept.m_unmatched )
                std::cout << "    differs: " << statement << std::endl;
        }
    }

    std::cout << "rules of all boards: " << same << " of " << rules << " the same" << std::endl;
}


/// A rule is written whole or not at all, and names are quoted as Altium's scopes quote them
BOOST_AUTO_TEST_CASE( RulesAltiumCannotSayAreNamedAndNamesAreQuoted )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    // Two libraries with a footprint of one name
    board->Footprints().front()->SetFPID( LIB_ID( wxS( "Other" ), wxS( "R_0603" ) ) );

    NETINFO_ITEM* odd = addNet( *board, wxString::FromUTF8( "D'\xC3\xA9\xCE\xA9" ) );
    board->Tracks().front()->SetNet( odd );

    const std::string rules =
            "(version 1)\n"
            "(rule \"library\" (constraint clearance (min 0.2mm)) (condition \"A.Library_Link == 'Library:R_0603'\"))\n"
            "(rule \"wild\" (constraint clearance (min 0.2mm)) (condition \"A.NetName == 'V*'\"))\n"
            "(rule \"absent\" (constraint clearance (min 0.2mm)) (condition \"A.NetName == 'NONE'\"))\n"
            "(rule \"sides\" (constraint clearance (min 0.2mm))\n"
            "  (condition \"A.NetName == 'VCC' || B.NetName == 'GND'\"))\n"
            "(rule \"ignored\" (severity ignore) (constraint clearance (min 0.2mm)))\n"
            "(rule \"large\" (constraint clearance (min 0.5mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"between\" (constraint physical_clearance (min 0.25mm)) (condition \"A.NetName == 'SIG'\"))\n"
            "(rule \"same\" (constraint physical_clearance (min 0.01mm))\n"
            "  (condition \"A.NetName == B.NetName\"))\n"
            "(rule \"quoted\" (constraint clearance (min 0.2mm))\n"
            "  (condition \"A.NetName == 'D\\'\xC3\xA9\xCE\xA9'\"))\n";

    const RULES_WRITTEN written = rulesWritten( *board, rules );

    for( const char* name : { "library", "wild", "absent", "sides" } )
        BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION, name ), 1 );

    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_IGNORED, wxS( "ignored" ) ), 1 );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE, wxS( "between" ) ), 1 );

    std::map<std::string, std::string> netScopes;

    for( const auto& record : written.Of( "Clearance" ) )
    {
        // A scope with a letter Latin-1 does not have is written as UTF-8, as Altium writes it
        const bool isWide = record.count( "%UTF8%SCOPE1EXPRESSION" ) > 0;
        netScopes[record.at( isWide ? "%UTF8%SCOPE1EXPRESSION" : "SCOPE1EXPRESSION" )] = record.at( "NETSCOPE" );
    }

    BOOST_CHECK_EQUAL( netScopes["All"], "DifferentNets" );

    const std::string quoted = "InNet('D''\xC3\xA9\xCE\xA9')";
    BOOST_CHECK_MESSAGE( netScopes.count( quoted ), "the quoted net name is not among the scopes" );
    BOOST_CHECK_EQUAL( written.Of( "Clearance" )[1].at( "NETSCOPE" ), "SameNet" );

    const RULES_WRITTEN broken = rulesWritten( *board, "(version 1)\n(rule \"open\" (constraint\n" );
    BOOST_CHECK_EQUAL( broken.losses.count( AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULES_UNREADABLE ) ), 1u );

    // A custom rule below the board's smallest clearance is what DRC applies, and what the file says
    board->GetDesignSettings().m_MinClearance = 250000;
    const std::string low = "(version 1)\n(rule \"low\" (constraint clearance (min 0.1mm)))\n";

    const RULES_WRITTEN written2 = rulesWritten( *board, low );
    BOOST_CHECK_LT( std::abs( std::stod( written2.Of( "Clearance" ).front().at( "GAP" ) ) - 0.1 / 0.0254 ), 0.01 );

    for( const auto& [pair, value] : appliedRules( *board, low, { CLEARANCE_CONSTRAINT } ) )
        BOOST_CHECK_EQUAL( value, 100000 );
}


/// A rule DRC ignores is named, and the file's other rules are written; of a file DRC cannot parse, none are
BOOST_AUTO_TEST_CASE( BadRulesAreTreatedAsDrcTreatsThem )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const RULES_WRITTEN written = rulesWritten(
            *board, "(version 1)\n(rule \"good\" (constraint clearance (min 0.7mm)))\n"
                    "(rule \"bad\" (constraint hole_size (min 0.2mm)) (condition \"B.NetName == 'SIG'\"))\n" );
    BOOST_CHECK_EQUAL( written.Of( "Clearance" ).front().at( "SCOPE1EXPRESSION" ), "All" );

    int named = 0;

    for( const auto& [reason, count] : written.losses )
        named += reason.EndsWith( wxS( ": bad" ) ) ? count : 0;

    BOOST_CHECK_EQUAL( named, 1 );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_REJECTED, wxS( "bad" ) ), 1 );

    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_brokenrules" ) );
    wxFileName       rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );

    const std::string broken = "(version 1)\n(rule \"good\" (constraint clearance (min 0.7mm)))\n(rule \"open\" (";
    FILE*             out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
    BOOST_REQUIRE( out );
    fwrite( broken.data(), 1, broken.size(), out );
    fclose( out );

    DRC_ENGINE engine( board.get(), &board->GetDesignSettings() );
    BOOST_CHECK_THROW( engine.InitEngine( rulesPath ), PARSE_ERROR );
    wxRemoveFile( rulesPath.GetFullPath() );

    const RULES_WRITTEN unread = rulesWritten( *board, broken );
    BOOST_CHECK_EQUAL( unread.losses.count( AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULES_UNREADABLE ) ), 1u );

    for( const auto& record : unread.Of( "Clearance" ) )
        BOOST_CHECK_NE( record.at( "GAP" ), written.Of( "Clearance" ).front().at( "GAP" ) );
}


/// The rules file is read as DRC reads it, as UTF-8, in a locale which is not (#1192)
BOOST_AUTO_TEST_CASE( RulesWithNonAsciiNamesAreWrittenInTheCLocale )
{
    std::unique_ptr<BOARD> board = ruleBoard();
    NETINFO_ITEM*          net = addNet( *board, wxString::FromUTF8( "Gr\xC3\xB6\xCE\xA9" ) );
    board->Tracks().front()->SetNet( net );

    const std::string locale = std::setlocale( LC_CTYPE, nullptr );

    // Plainly "C", and with what the locale converts a narrow string by being Latin-1, as a Windows code page is
    for( bool isLatin1 : { false, true } )
    {
        BOOST_TEST_CONTEXT( ( isLatin1 ? "Latin-1" : "C" ) )
        {
            std::optional<KI_TEST::SCOPED_LATIN1_LOCALE> latin1;

            if( isLatin1 )
                latin1.emplace();
            else
                std::setlocale( LC_CTYPE, "C" );

            const RULES_WRITTEN written =
                    rulesWritten( *board, "(version 1)\n(rule \"wide\" (constraint clearance (min 0.7mm))\n"
                                          "  (condition \"A.NetName == 'Gr\xC3\xB6\xCE\xA9'\"))\n" );

            BOOST_CHECK_EQUAL( written.losses.count( AltiumPcbLossText( ALTIUM_PCB_LOSS::CUSTOM_RULES_UNREADABLE ) ),
                               0u );

            const std::string scope = "InNet('Gr\xC3\xB6\xCE\xA9')";
            int               found = 0;

            for( const auto& record : written.Of( "Clearance" ) )
            {
                for( const auto& [key, value] : record )
                    found += value == scope ? 1 : 0;
            }

            BOOST_CHECK_GE( found, 1 );
        }
    }

    std::setlocale( LC_CTYPE, locale.c_str() );
}


/// A custom rule stands in place of the general rule of the same scope, a disabled one too
BOOST_AUTO_TEST_CASE( NoRuleIsWrittenTwice )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const RULES_WRITTEN written =
            rulesWritten( *board, "(version 1)\n(rule \"parts\" (constraint courtyard_clearance (min 0.1mm)))\n"
                                  "(rule \"width\" (constraint track_width (min 0.2mm)))\n" );

    for( const char* kind : { "ComponentClearance", "Width" } )
    {
        int count = 0;

        for( const auto& record : written.Of( kind ) )
            count += record.at( "SCOPE1EXPRESSION" ) == "All";

        BOOST_CHECK_EQUAL( count, 1 );
    }
}


/// A scope longer than the 255 characters of a short string is written whole
BOOST_AUTO_TEST_CASE( ALongScopeIsNotCut )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    std::string condition;

    for( int i = 0; i < 30; i++ )
        condition += ( i ? " || " : "" ) + std::string( "A.Reference == 'PART" ) + std::to_string( i ) + "'";

    const RULES_WRITTEN written =
            rulesWritten( *board, "(version 1)\n(rule \"many\" (constraint clearance (min 0.2mm))\n"
                                  "  (condition \""
                                          + condition + "\"))\n" );
    const std::string scope = written.Of( "Clearance" ).front().at( "SCOPE1EXPRESSION" );

    BOOST_CHECK_GT( scope.size(), 500u );
    BOOST_CHECK( scope.ends_with( "InComponent('PART29')" ) );
}


/// Each rule's scope names a class of its own pads, whatever the rules are called
BOOST_AUTO_TEST_CASE( PadClassesKeepTheirOwnPads )
{
    std::unique_ptr<BOARD>        board = ruleBoard();
    std::shared_ptr<NET_SETTINGS> netSettings = board->GetDesignSettings().m_NetSettings;

    // A net class with the name a pad class of the rule "z" would take
    std::shared_ptr<NETCLASS> taken = std::make_shared<NETCLASS>( wxS( "z pads" ), false );
    taken->SetClearance( 300000 );
    netSettings->SetNetclass( wxS( "z pads" ), taken );
    netSettings->SetNetclassPatternAssignment( wxS( "SIG" ), wxS( "z pads" ) );
    netSettings->RecomputeEffectiveNetclasses();

    for( NETINFO_ITEM* net : board->GetNetInfo() )
        net->SetNetClass( netSettings->GetEffectiveNetClass( net->GetNetname() ) );

    const std::vector<std::pair<std::string, std::string>> rules = {
        { "x", "R1-1" }, { "x", "R1-2" }, { "y*", "Q1-1" }, { "y?", "Q1-2" }, { "z", "Q2-1" }
    };
    std::string text = "(version 1)\n";

    for( size_t i = 0; i < rules.size(); i++ )
    {
        const std::string& pad = rules[i].second;
        text += "(rule \"" + rules[i].first + "\" (constraint clearance (min " + std::to_string( i + 1 )
                + "mm))\n  (condition \"A.Reference == '" + pad.substr( 0, 2 ) + "' && A.Pad_Number == '"
                + pad.substr( 3 ) + "'\"))\n";
    }

    const RULES_WRITTEN written = rulesWritten( *board, text );
    int                 found = 0;

    for( const auto& record : written.Of( "Clearance" ) )
    {
        const std::string scope = record.at( "SCOPE1EXPRESSION" );

        if( !scope.starts_with( "InPadClass('" ) )
            continue;

        const wxString name = wxString::FromUTF8( scope.substr( 12, scope.size() - 14 ) );
        const size_t   rule = std::lround( std::stod( record.at( "GAP" ) ) * 0.0254 ) - 1;
        int            classes = 0;

        BOOST_CHECK( name != wxS( "z pads" ) );

        for( const auto& [className, members] : written.padClasses )
        {
            if( className == name )
            {
                classes++;
                BOOST_REQUIRE_EQUAL( members.size(), 1u );
                BOOST_CHECK_EQUAL( members.front().ToStdString(), rules.at( rule ).second );
            }
        }

        BOOST_CHECK_EQUAL( classes, 1 );
        found++;
    }

    BOOST_CHECK_EQUAL( found, 5 );
}


/// A physical clearance is written for every pair, or for one net's own, only where the custom rules allow it
BOOST_AUTO_TEST_CASE( APhysicalClearanceRespectsTheCustomClearances )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    auto rule = []( const std::string& aName, const std::string& aKind, const std::string& aValue )
    {
        return "(rule \"" + aName + "\" (constraint " + aKind + " (min " + aValue
               + "mm)) (condition \"A.NetName == 'SIG'\"))\n";
    };

    // Above a larger clearance it would win in Altium over what DRC holds
    RULES_WRITTEN written = rulesWritten( *board, "(version 1)\n" + rule( "large", "clearance", "0.5" )
                                                          + rule( "body", "physical_clearance", "0.3" ) );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE, wxS( "body" ) ), 1 );

    // And kept to one net's own pairs it would be gone for a smaller clearance's
    written = rulesWritten( *board, "(version 1)\n" + rule( "small", "clearance", "0.05" )
                                            + rule( "body", "physical_clearance", "0.1" ) );
    BOOST_CHECK_EQUAL( written.Lost( ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE, wxS( "body" ) ), 1 );

    // Under a larger clearance, which Altium tries first, and over every smaller one it holds for every pair
    written = rulesWritten( *board, "(version 1)\n" + rule( "body", "physical_clearance", "0.5" )
                                            + rule( "large", "clearance", "0.6" ) );
    int anyNet = 0;

    for( const auto& record : written.Of( "Clearance" ) )
        anyNet += record.at( "NETSCOPE" ) == "AnyNet";

    BOOST_CHECK_EQUAL( anyNet, 1 );
}


/// A hole size rule whose via diameter rule is not written is written by itself, whichever comes first
BOOST_AUTO_TEST_CASE( AHoleRuleIsNotLostWithItsViaRule )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const std::string hole = "(rule \"drill\" (constraint hole_size (min 0.3mm)) (condition \"A.Type == 'Via'\"))\n";
    const std::string sides = "(rule \"size\" (constraint via_diameter (min 0.5mm))\n"
                              "  (condition \"A.Type == 'Via' && B.NetName == 'SIG'\"))\n";
    const std::string wide = "(rule \"wide\" (constraint via_diameter (max 1mm)) "
                             "(condition \"A.NetName == 'SIG'\"))\n";
    const std::string half = "(rule \"size\" (constraint via_diameter (min 0.5mm)) "
                             "(condition \"A.Type == 'Via'\"))\n";

    for( const std::string& rules : { hole + sides, sides + hole, wide + hole + half, wide + half + hole } )
    {
        const RULES_WRITTEN written = rulesWritten( *board, "(version 1)\n" + rules );
        int                 holes = 0;

        for( const auto& record : written.Of( "HoleSize" ) )
            holes += record.at( "SCOPE1EXPRESSION" ) == "IsVia";

        BOOST_CHECK_EQUAL( holes, 1 );
    }
}


/// An edge clearance holds for copper, as DRC measures it; one Altium made keeps the scope Altium gave it
BOOST_AUTO_TEST_CASE( AnEdgeClearanceIsForCopper )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    auto scopesOf = [&]( const std::string& aRules )
    {
        std::vector<std::string> scopes;

        for( const auto& record : rulesWritten( *board, "(version 1)\n" + aRules ).Of( "BoardOutlineClearance" ) )
            scopes.push_back( record.at( "SCOPE1EXPRESSION" ) );

        return scopes;
    };

    const std::vector<std::string> general = scopesOf( "" );
    BOOST_REQUIRE_EQUAL( general.size(), 1u );
    const std::string copper = general.front();

    std::vector<std::string> scopes = scopesOf( "(rule \"e\" (constraint edge_clearance (min 0.3mm)))\n" );
    BOOST_REQUIRE_EQUAL( scopes.size(), 1u );
    BOOST_CHECK_EQUAL( scopes.front(), copper );

    scopes = scopesOf( "(rule \"e\" (constraint edge_clearance (min 0.3mm))\n"
                       "  (condition \"A.NetName == 'SIG' || A.NetName == 'VCC'\"))\n" );
    BOOST_REQUIRE_EQUAL( scopes.size(), 2u );
    BOOST_CHECK_EQUAL( scopes.front(), "(InNet('SIG') Or InNet('VCC')) And " + copper );

    // A condition which names layers says itself what it is for
    scopes = scopesOf( "(rule \"e\" (constraint edge_clearance (min 0.3mm)) (condition \"A.Layer == 'F.Cu'\"))\n" );
    BOOST_REQUIRE_EQUAL( scopes.size(), 2u );
    BOOST_CHECK( !scopes.front().starts_with( "OnLayer('Top Layer') And" ) );

    // The importer's name for a rule of Altium's
    scopes = scopesOf( "(rule \"Altium BoardOutline e\" (constraint edge_clearance (min 0.3mm)))\n" );
    BOOST_REQUIRE_EQUAL( scopes.size(), 1u );
    BOOST_CHECK_EQUAL( scopes.front(), "All" );
}


/// The copper scope an edge clearance is written with comes back, and goes out again
BOOST_AUTO_TEST_CASE( AnEdgeClearanceGoesRoundTwice )
{
    std::unique_ptr<BOARD> board = ruleBoard();
    const std::string      rules = "(version 1)\n(rule \"e\" (constraint edge_clearance (min 0.3mm)))\n";

    checkRulesSurvive( *board, rules, { EDGE_CLEARANCE_CONSTRAINT } );

    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_edgetwice" ) );
    board->SetFileName( path.GetFullPath() );
    wxFileName rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );
    FILE* out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
    BOOST_REQUIRE( out );
    fwrite( rules.data(), 1, rules.size(), out );
    fclose( out );

    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), *board );
    wxRemoveFile( rulesPath.GetFullPath() );

    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    wxRemoveFile( path.GetFullPath() );
    BOOST_REQUIRE( back );
    BOOST_CHECK_LT( std::abs( back->GetDesignSettings().m_CopperEdgeClearance - 3 * MM / 10 ), 100 );

    const RULES_WRITTEN again = rulesWritten( *board, std::string( plugin.GetImportedDesignRules().utf8_str() ) );

    for( const auto& [reason, count] : again.losses )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "BoardOutline" ) ), reason );

    BOOST_REQUIRE_EQUAL( again.Of( "BoardOutlineClearance" ).size(), 1u );
    BOOST_CHECK( again.Of( "BoardOutlineClearance" ).front().at( "SCOPE1EXPRESSION" ).find( "OnLayer(" )
                 != std::string::npos );
}

/// Altium adds its default rule of a kind only to a file with none of that kind, so a scoped custom rule must not be the
/// only one of its kind: every other object would be left without a rule
BOOST_AUTO_TEST_CASE( AShortAllowanceLeavesOtherShortsForbidden )
{
    std::unique_ptr<BOARD> board = ruleBoard();

    const RULES_WRITTEN written =
            rulesWritten( *board, "(version 1)\n"
                                  "(rule \"star\" (constraint clearance (min -1mm))\n"
                                  "    (condition \"A.Reference == 'Q1' && B.Reference == 'Q1'\"))\n"
                                  "(rule \"other\" (constraint clearance (min -1mm))\n"
                                  "    (condition \"A.Reference == 'Q2' && B.Reference == 'Q2'\"))\n" );

    const auto shorts = written.Of( "ShortCircuit" );
    BOOST_REQUIRE_EQUAL( shorts.size(), 3u );
    BOOST_CHECK_EQUAL( shorts[0].at( "ALLOWED" ), "TRUE" );
    BOOST_CHECK_EQUAL( shorts[1].at( "ALLOWED" ), "TRUE" );
    BOOST_CHECK_EQUAL( shorts[2].at( "ALLOWED" ), "FALSE" );
    BOOST_CHECK_EQUAL( shorts[2].at( "SCOPE1EXPRESSION" ), "All" );
    BOOST_CHECK_EQUAL( shorts[2].at( "SCOPE2EXPRESSION" ), "All" );
    BOOST_CHECK_EQUAL( shorts[2].at( "PRIORITY" ), "3" );
    BOOST_CHECK_EQUAL( shorts[2].at( "ENABLED" ), "TRUE" );
    BOOST_CHECK_EQUAL( shorts[2].at( "NETSCOPE" ), shorts[0].at( "NETSCOPE" ) );

    // A board which allows every short is not then forbidden them
    const RULES_WRITTEN every =
            rulesWritten( *board, "(version 1)\n(rule \"all\" (constraint clearance (min -1mm)))\n" );
    BOOST_REQUIRE_EQUAL( every.Of( "ShortCircuit" ).size(), 1u );
    BOOST_CHECK_EQUAL( every.Of( "ShortCircuit" )[0].at( "ALLOWED" ), "TRUE" );
}


static const std::string SCOPED_RULES_OF_KINDS_WITH_NO_GENERAL_ONE =
        "(version 1)\n"
        "(rule \"star\" (constraint clearance (min -1mm))\n"
        "    (condition \"A.Reference == 'Q1' && B.Reference == 'Q1'\"))\n"
        "(rule \"ring\" (constraint annular_width (min 0.2mm)) (condition \"A.Type == 'Via'\"))\n"
        "(rule \"yard\" (constraint courtyard_clearance (min 0.5mm)) (condition \"A.Reference == 'Q1'\"))\n"
        "(rule \"solid\" (constraint zone_connection solid) (condition \"A.Reference == 'Q1'\"))\n";


/// A board whose pads no polygon reaches, so that no zone gives a common connection
static std::unique_ptr<BOARD> boardWithoutZones()
{
    std::unique_ptr<BOARD> board = ruleBoard();

    for( ZONE* zone : std::vector<ZONE*>( board->Zones() ) )
    {
        board->Remove( zone );
        delete zone;
    }

    board->GetDesignSettings().m_ViasMinAnnularWidth = 130000;
    return board;
}


BOOST_AUTO_TEST_CASE( AScopedRuleHasARuleOfItsKindForTheRest )
{
    std::unique_ptr<BOARD> board = boardWithoutZones();
    const RULES_WRITTEN    written = rulesWritten( *board, SCOPED_RULES_OF_KINDS_WITH_NO_GENERAL_ONE );

    for( const char* kind : { "ShortCircuit", "MinimumAnnularRing", "ComponentClearance", "PolygonConnect" } )
    {
        BOOST_TEST_CONTEXT( kind )
        {
            const auto records = written.Of( kind );
            BOOST_REQUIRE_EQUAL( records.size(), 2u );
            BOOST_CHECK_NE( records[0].at( "SCOPE1EXPRESSION" ), "All" );
            const bool isRing = std::string( kind ) == "MinimumAnnularRing";
            BOOST_CHECK_EQUAL( records[1].at( "SCOPE1EXPRESSION" ), isRing ? PLATED_ONLY : "All" );
            BOOST_CHECK_EQUAL( records[1].at( "SCOPE2EXPRESSION" ), "All" );
            BOOST_CHECK_EQUAL( records[1].at( "ENABLED" ), "TRUE" );
            BOOST_CHECK_EQUAL( records[1].at( "PRIORITY" ), "2" );
        }
    }

    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" ).back().at( "MINIMUMRING" ), "5.1181mil" );
    // Altium takes a gap of 0 for no check at all, and with the smallest one reports what overlaps or touches
    BOOST_CHECK_EQUAL( written.Of( "ComponentClearance" ).back().at( "GAP" ), "0.001mil" );
    BOOST_CHECK_EQUAL( written.Of( "ComponentClearance" ).back().at( "VERTICALGAP" ), "0.001mil" );
    BOOST_CHECK_EQUAL( written.Of( "PolygonConnect" ).back().at( "CONNECTSTYLE" ), "Relief" );

    // Without custom rules no rule is added but the ring's, which Altium has no default of
    const RULES_WRITTEN plain = rulesWritten( *board, "(version 1)\n" );
    BOOST_CHECK( plain.Of( "ShortCircuit" ).empty() );
    BOOST_REQUIRE_EQUAL( plain.Of( "MinimumAnnularRing" ).size(), 1u );
    BOOST_CHECK( plain.Of( "PolygonConnect" ).empty() );
    BOOST_REQUIRE_EQUAL( plain.Of( "ComponentClearance" ).size(), 1u );
    BOOST_CHECK_EQUAL( plain.Of( "ComponentClearance" )[0].at( "ENABLED" ), "FALSE" );
}


/// The rules an import gives, without its comments and the lines they leave empty
static std::string rulesOnly( const wxString& aRules )
{
    std::string out;

    for( const wxString& line : wxSplit( aRules, '\n' ) )
    {
        if( !line.IsEmpty() && !line.StartsWith( wxS( "#" ) ) )
            out += std::string( line.utf8_str() ) + "\n";
    }

    return out;
}


/// Export with \a aRules, import, and again with what the import gave: three times.  The rules of each import.
static std::vector<std::string> exportedAndImportedThrice( std::unique_ptr<BOARD> aBoard, std::string aRules )
{
    std::vector<std::string> imported;

    for( int round = 0; round < 3; round++ )
    {
        const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_restrules" ) );
        aBoard->SetFileName( path.GetFullPath() );
        wxFileName rulesPath( path );
        rulesPath.SetExt( wxS( "kicad_dru" ) );
        FILE* out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
        BOOST_REQUIRE( out );
        fwrite( aRules.data(), 1, aRules.size(), out );
        fclose( out );

        ALTIUM_PCBDOC_WRITER writer;
        writer.Write( path.GetFullPath(), *aBoard );
        wxRemoveFile( rulesPath.GetFullPath() );

        PCB_IO_ALTIUM_DESIGNER plugin;
        aBoard = plugin.LoadBoard( path.GetFullPath(), nullptr );
        wxRemoveFile( path.GetFullPath() );
        BOOST_REQUIRE( aBoard );

        aRules = std::string( plugin.GetImportedDesignRules().utf8_str() );
        imported.push_back( rulesOnly( plugin.GetImportedDesignRules() ) );
    }

    return imported;
}


BOOST_AUTO_TEST_CASE( TheRulesForTheRestComeBackTheSame )
{
    std::unique_ptr<BOARD> board = boardWithoutZones();
    board->GetDesignSettings().m_TrackMinWidth = 0;

    const std::vector<std::string> imported = exportedAndImportedThrice(
            std::move( board ),
            SCOPED_RULES_OF_KINDS_WITH_NO_GENERAL_ONE
                    + "(rule \"tracks\" (constraint clearance (min 0.4mm)) (condition \"A.Type == 'Track'\"))\n"
                      "(rule \"close\" (constraint courtyard_clearance (min 0mm)) (condition \"A.Reference == "
                      "'Q2'\"))\n" );

    BOOST_CHECK_EQUAL( imported[0], imported[1] );
    BOOST_CHECK_EQUAL( imported[1], imported[2] );
    BOOST_CHECK( imported[0].find( "(constraint courtyard_clearance (min 0mm))" ) != std::string::npos );
    BOOST_CHECK( imported[0].find( "(constraint track_width (min 0mm)" ) != std::string::npos );
}


BOOST_AUTO_TEST_CASE( TheRulesOfABoardWithoutRulesComeBackTheSame )
{
    const std::vector<std::string> imported = exportedAndImportedThrice( boardWithoutZones(), "(version 1)\n" );

    BOOST_CHECK_EQUAL( imported[0], imported[1] );
    BOOST_CHECK_EQUAL( imported[1], imported[2] );
    BOOST_CHECK( imported[0].find( "(constraint annular_width (min 0.13mm))" ) != std::string::npos );
}


/// Altium adds no annular ring rule of its own, and DRC holds vias and plated pads, but no unplated hole, to the ring
BOOST_AUTO_TEST_CASE( EveryBoardHasARingRuleForItsPlatedHoles )
{
    std::unique_ptr<BOARD> board = boardWithoutZones();

    RULES_WRITTEN written = rulesWritten( *board, "(version 1)\n" );
    BOOST_REQUIRE_EQUAL( written.Of( "MinimumAnnularRing" ).size(), 1u );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" )[0].at( "SCOPE1EXPRESSION" ), PLATED_ONLY );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" )[0].at( "MINIMUMRING" ), "5.1181mil" );

    // A rule for every object takes its place, and with its scope
    written = rulesWritten( *board, "(version 1)\n(rule \"ring\" (constraint annular_width (min 0.2mm)))\n" );
    BOOST_REQUIRE_EQUAL( written.Of( "MinimumAnnularRing" ).size(), 1u );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" )[0].at( "SCOPE1EXPRESSION" ), PLATED_ONLY );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" )[0].at( "MINIMUMRING" ), "7.8740mil" );

    // A rule the importer made of one of Altium's keeps Altium's scope, and needs no other
    written = rulesWritten( *board, "(version 1)\n(rule \"Altium AnnularRing MinimumAnnularRing\" "
                                    "(constraint annular_width (min 0.2mm)))\n" );
    BOOST_REQUIRE_EQUAL( written.Of( "MinimumAnnularRing" ).size(), 1u );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" )[0].at( "SCOPE1EXPRESSION" ), "All" );

    // The importer's reading of the scope holds the vias and plated pads of the board to the rule
    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_ring" ) );
    board->SetFileName( path.GetFullPath() );
    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), *board );
    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    wxRemoveFile( path.GetFullPath() );
    BOOST_REQUIRE( back );

    const wxFileName  rulesPath( wxFileName::GetTempDir(), wxS( "kictium_pcbdoc_ring.kicad_dru" ) );
    const std::string rules( plugin.GetImportedDesignRules().utf8_str() );
    FILE*             out = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
    BOOST_REQUIRE( out );
    fwrite( rules.data(), 1, rules.size(), out );
    fclose( out );
    back->BuildConnectivity();
    DRC_ENGINE engine( back.get(), &back->GetDesignSettings() );
    engine.InitEngine( rulesPath );
    wxRemoveFile( rulesPath.GetFullPath() );

    PCB_VIA* via = nullptr;

    for( PCB_TRACK* track : back->Tracks() )
    {
        if( track->Type() == PCB_VIA_T )
            via = static_cast<PCB_VIA*>( track );
    }

    BOOST_REQUIRE( via );
    const DRC_CONSTRAINT ring = engine.EvalRules( ANNULAR_WIDTH_CONSTRAINT, via, nullptr, F_Cu );
    BOOST_REQUIRE( ring.GetParentRule() );
    BOOST_CHECK( ring.GetParentRule()->m_Name.StartsWith( wxS( "Altium AnnularRing" ) ) );

    // Written again with what the import gave, it is still one rule of the same scope
    written = rulesWritten( *back, rules );
    BOOST_REQUIRE_EQUAL( written.Of( "MinimumAnnularRing" ).size(), 1u );
    BOOST_CHECK_EQUAL( written.Of( "MinimumAnnularRing" )[0].at( "SCOPE1EXPRESSION" ), PLATED_ONLY );

    // No smallest width, no rule
    board->GetDesignSettings().m_ViasMinAnnularWidth = 0;
    BOOST_CHECK( rulesWritten( *board, "(version 1)\n" ).Of( "MinimumAnnularRing" ).empty() );
}


/// Altium takes a courtyard gap of 0 for no check.  A negative one it writes itself, and stays as it is
BOOST_AUTO_TEST_CASE( ACourtyardRuleHasNoGapOfZero )
{
    std::unique_ptr<BOARD> board = boardWithoutZones();

    const RULES_WRITTEN written =
            rulesWritten( *board, "(version 1)\n(rule \"close\" (constraint courtyard_clearance (min 0mm)) "
                                  "(condition \"A.Reference == 'Q2'\"))\n"
                                  "(rule \"over\" (constraint courtyard_clearance (min -1mm)) "
                                  "(condition \"A.Reference == 'Q3'\"))\n" );

    std::set<std::string> gaps;

    for( const auto& record : written.Of( "ComponentClearance" ) )
    {
        BOOST_CHECK_EQUAL( record.at( "GAP" ), record.at( "VERTICALGAP" ) );
        gaps.insert( record.at( "GAP" ) );
    }

    BOOST_CHECK( gaps == std::set<std::string>( { "0.001mil", "-39.3701mil" } ) );
}


/// Altium shows a smallest width of 0 as 99999 mil
BOOST_AUTO_TEST_CASE( AWidthRuleHasNoMinimumOfZero )
{
    std::unique_ptr<BOARD> board = boardWithoutZones();
    board->GetDesignSettings().m_TrackMinWidth = 0;

    const RULES_WRITTEN written =
            rulesWritten( *board, "(version 1)\n(rule \"thin\" (constraint track_width (max 1mm)) "
                                  "(condition \"A.NetName == 'SIG'\"))\n" );

    BOOST_REQUIRE_GE( written.Of( "Width" ).size(), 2u );

    for( const auto& record : written.Of( "Width" ) )
        BOOST_CHECK_EQUAL( record.at( "MINLIMIT" ), "0.0001mil" );
}

/// The one object the conditions below test: the value of each property they name
using SCOPE_OBJECT = std::map<std::string, std::string>;


/// Whether \a aObject satisfies a condition of the rules language, read from \a aAt: an "or" of "and"s of tests
static bool holds( const std::string& aCondition, size_t& aAt, const SCOPE_OBJECT& aObject )
{
    auto take = [&]( const std::string& aToken )
    {
        while( aAt < aCondition.size() && aCondition[aAt] == ' ' )
            aAt++;

        if( aCondition.compare( aAt, aToken.size(), aToken ) != 0 )
            return false;

        aAt += aToken.size();
        return true;
    };

    auto quoted = [&]()
    {
        BOOST_REQUIRE_MESSAGE( take( "'" ), aCondition );
        const size_t      end = aCondition.find( '\'', aAt );
        const std::string text = aCondition.substr( aAt, end - aAt );
        aAt = end + 1;
        return text;
    };

    std::function<bool()> factor = [&]() -> bool
    {
        if( take( "!" ) )
            return !factor();

        if( take( "(" ) )
        {
            const bool value = holds( aCondition, aAt, aObject );
            BOOST_REQUIRE_MESSAGE( take( ")" ), aCondition );
            return value;
        }

        if( take( "true" ) )
            return true;

        BOOST_REQUIRE_MESSAGE( take( "A." ), aCondition );

        if( take( "hasNetclass(" ) )
        {
            const bool value = aObject.at( "NetClass" ) == quoted();
            take( ")" );
            return value;
        }

        const size_t      end = aCondition.find_first_of( " =!", aAt );
        const std::string field = aCondition.substr( aAt, end - aAt );
        aAt = end;

        const bool isNegated = take( "!=" );
        BOOST_REQUIRE_MESSAGE( isNegated || take( "==" ), aCondition );
        return ( aObject.at( field ) == quoted() ) != isNegated;
    };

    bool any = false;

    do
    {
        bool all = true;

        do
        {
            all = factor() && all;
        } while( take( "&&" ) );

        any = any || all;
    } while( take( "||" ) );

    return any;
}


/// Every object there can be of the properties the conditions name
static std::vector<SCOPE_OBJECT> everyObject()
{
    std::vector<SCOPE_OBJECT> objects{ {} };

    const std::vector<std::pair<std::string, std::vector<std::string>>> properties = {
        { "Type", { "Pad", "Via", "Track", "Zone" } },
        { "Layer", { "F.Cu", "B.Cu", "none" } },
        { "NetClass", { "Power", "Default" } },
        { "NetName", { "SIG", "VCC" } },
        { "Reference", { "Q1", "Q2", "R1" } },
        { "Name", { "GND", "none" } },
        { "Pad_Number", { "1", "2" } }
    };

    for( const auto& [property, values] : properties )
    {
        std::vector<SCOPE_OBJECT> wider;

        for( const SCOPE_OBJECT& object : objects )
        {
            for( const std::string& value : values )
            {
                wider.push_back( object );
                wider.back()[property] = value;
            }
        }

        objects = std::move( wider );
    }

    return objects;
}


/**
 * Write each condition as a clearance rule's, read its scope back as the importer does, and hold the two to the same
 * truth table.  Each rule has a gap of its own, by which its record is found.
 *
 * @return how many of the conditions were written.
 */
static int checkScopesMeanTheirConditions( const std::vector<std::string>& aConditions )
{
    std::string rules = "(version 1)\n";

    for( size_t i = 0; i < aConditions.size(); i++ )
    {
        rules += "(rule \"r" + std::to_string( i ) + "\" (constraint clearance (min "
                 + std::to_string( 1.0 + i / 1000.0 ) + "mm))\n    (condition \"" + aConditions[i] + "\"))\n";
    }

    std::unique_ptr<BOARD> board = ruleBoard();
    const RULES_WRITTEN    written = rulesWritten( *board, rules );

    ALTIUM_RULES_BOARD_CONTEXT context;
    context.m_NetNames = { wxS( "VCC" ), wxS( "GND" ), wxS( "SIG" ) };
    context.m_References = { wxS( "Q1" ), wxS( "Q2" ), wxS( "R1" ) };
    context.m_NetClassNames = { wxS( "Power" ) };
    context.m_CopperLayers = { { wxS( "F.Cu" ), LT_SIGNAL }, { wxS( "B.Cu" ), LT_SIGNAL } };

    ALTIUM_DESIGN_RULES importer( {}, written.classes, context );

    const std::vector<SCOPE_OBJECT> objects = everyObject();
    int                             checked = 0;

    for( const auto& record : written.Of( "Clearance" ) )
    {
        // The general and net class rules have gaps below those of the conditions
        const long i = std::lround( std::stod( record.at( "GAP" ) ) * 25.4 ) - 1000;

        if( i < 0 || i >= static_cast<long>( aConditions.size() ) )
            continue;

        const std::string& scope = record.at( "SCOPE1EXPRESSION" );
        const auto         read = importer.TranslateScope( wxString::FromUTF8( scope ), wxS( "A" ) );
        std::string        back;

        if( std::holds_alternative<wxString>( read ) )
            back = std::string( std::get<wxString>( read ).utf8_str() );

        for( const SCOPE_OBJECT& object : objects )
        {
            size_t     at = 0;
            const bool expected = holds( aConditions[i], at, object );
            at = 0;
            const bool got = back.empty() ? std::get<bool>( read ) : holds( back, at, object );

            if( expected != got )
            {
                BOOST_ERROR( aConditions[i] + "\n  was written as " + scope + "\n  which reads as " + back );
                break;
            }
        }

        checked++;
    }

    return checked;
}


/// A scope is put together from parts, and an "or" among them has to keep its parentheses wherever it is put
BOOST_AUTO_TEST_CASE( AScopeKeepsTheParenthesesOfItsCondition )
{
    const std::string layers = "(A.Layer == 'F.Cu' || A.Layer == 'B.Cu')";
    const std::string kinds = "(A.Type == 'Pad' || A.Type == 'Via')";
    const std::string zone = "A.Type == 'Zone' && A.Name == 'GND' && " + layers;
    const std::string pad = "A.Reference == 'Q2' && A.Pad_Number == '1' && " + layers;
    const std::string twice = "A.NetClass == 'Power' && (" + kinds + " && " + kinds + ")";

    const std::vector<std::string> conditions = {
        zone, pad, twice, "!(" + zone + ")", "!(" + pad + ")", "A.NetName == 'SIG' && !(" + kinds + " && " + kinds + ")"
    };

    BOOST_CHECK_EQUAL( checkScopesMeanTheirConditions( conditions ), static_cast<int>( conditions.size() ) );
}


BOOST_AUTO_TEST_CASE( AnyScopeMeansItsCondition )
{
    const std::vector<std::string> tests = { "A.Type == 'Pad'", "A.Type == 'Via'", "A.Type == 'Track'",
                                             "A.Type == 'Zone'", "A.Layer == 'F.Cu'", "A.Layer == 'B.Cu'",
                                             "A.NetName == 'SIG'", "A.NetClass == 'Power'", "A.Reference == 'Q1'",
                                             // Two tests which make one of Altium's between them
                                             "A.Type == 'Zone' && A.Name == 'GND'",
                                             "A.Reference == 'Q2' && A.Pad_Number == '1'" };

    // The generator's own values, not a distribution's, are the same with every standard library
    std::mt19937 random( 1235 );

    std::function<std::string( int, bool )> condition = [&]( int aDepth, bool aIsInAnd ) -> std::string
    {
        const unsigned choice = aDepth == 0 ? 0 : random() % 5;

        if( choice == 0 )
        {
            const std::string test = tests[random() % tests.size()];
            const bool        isPair = test.find( "&&" ) != std::string::npos;
            return isPair && !aIsInAnd ? "(" + test + ")" : test;
        }

        if( choice == 1 )
            return "!(" + condition( aDepth - 1, true ) + ")";

        const bool        isAnd = choice == 2 || choice == 3;
        const std::string first = condition( aDepth - 1, isAnd );
        std::string       result = first;

        // Now and then the same part twice, which is written once
        result += ( isAnd ? " && " : " || " ) + ( random() % 4 == 0 ? first : condition( aDepth - 1, isAnd ) );

        return "(" + result + ")";
    };

    std::vector<std::string> conditions;

    for( int i = 0; i < 1500; i++ )
        conditions.push_back( condition( 3, true ) );

    // Some say nothing Altium can, and some the same as one before them
    const int checked = checkScopesMeanTheirConditions( conditions );
    BOOST_TEST_MESSAGE( "scopes compared: " << checked );
    BOOST_CHECK_GT( checked, 500 );
}


BOOST_AUTO_TEST_CASE( ComponentClearanceRule )
{
    std::unique_ptr<BOARD> board = syntheticBoard();

    const wxFileName path = tempBoard( wxS( "kictium_pcbdoc_componentrule" ) );
    board->SetFileName( path.GetFullPath() );

    wxFileName rulesPath( path );
    rulesPath.SetExt( wxS( "kicad_dru" ) );

    {
        FILE* file = wxFopen( rulesPath.GetFullPath(), wxS( "wb" ) );
        BOOST_REQUIRE( file );
        const std::string text =
                "(version 1)\n(rule \"Altium Clearance Star point\"\n    (constraint clearance (min 0mm))\n"
                "    (condition \"A.Reference == 'SP1' && B.Reference == 'SP1'\"))\n"
                "(rule \"Altium Clearance Mounting\"\n    (constraint clearance (min 0.1mm))\n"
                "    (condition \"A.Reference == 'MH1'\"))\n";
        fwrite( text.data(), 1, text.size(), file );
        fclose( file );
    }

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    wxRemoveFile( rulesPath.GetFullPath() );

    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "Rules6", "Data" );

    std::map<std::string, std::string> secondScopeOf;

    for( size_t at = 0; at < data.size(); )
    {
        const uint32_t length = u32At( data, at + 2 );
        const auto     properties = propertiesAt( data, at + 6, length );

        if( properties.at( "RULEKIND" ) == "Clearance" )
            secondScopeOf[properties.at( "SCOPE1EXPRESSION" )] = properties.at( "SCOPE2EXPRESSION" );

        at += 6 + length;
    }

    BOOST_CHECK_EQUAL( secondScopeOf["InComponent('SP1')"], "InComponent('SP1')" );
    BOOST_CHECK_EQUAL( secondScopeOf["InComponent('MH1')"], "All" );
}


/**
 * A footprint's rule area is held in the footprint's frame, so a board writes it at the footprint's place; a ring (an
 * outline joined to its hole by a seam, which is how a keep-out drawn as a wide arc is held) is written as an outline
 * with a hole and no seam
 */
BOOST_AUTO_TEST_CASE( FootprintRuleAreaRingAtTheFootprintsPlace )
{
    constexpr int OUTER_RADIUS = 5 * MM;
    constexpr int INNER_RADIUS = 5 * MM - 200000;

    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    const VECTOR2I corners[4] = { VECTOR2I( -10 * MM, -10 * MM ), VECTOR2I( 60 * MM, -10 * MM ),
                                  VECTOR2I( 60 * MM, 40 * MM ), VECTOR2I( -10 * MM, 40 * MM ) };

    for( int i = 0; i < 4; i++ )
    {
        PCB_SHAPE* edge = new PCB_SHAPE( board.get(), SHAPE_T::SEGMENT );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( corners[i] );
        edge->SetEnd( corners[( i + 1 ) % 4] );
        edge->SetWidth( 100000 );
        board->Add( edge );
    }

    const VECTOR2I place( 30 * MM, 20 * MM );
    FOOTPRINT*     footprint = addFootprint( *board, wxS( "U1" ), wxS( "Part" ), place );

    ZONE* zone = new ZONE( footprint );
    zone->SetIsRuleArea( true );
    zone->SetLayerSet( LSET::AllCuMask( 2 ) );
    zone->SetDoNotAllowTracks( true );
    zone->SetDoNotAllowVias( true );
    zone->SetDoNotAllowZoneFills( true );
    zone->SetDoNotAllowPads( true );
    zone->SetDoNotAllowFootprints( false );

    SHAPE_POLY_SET ring;
    ring.NewOutline();

    for( int i = 0; i < 90; i++ )
        ring.Append( KiROUND( OUTER_RADIUS * std::cos( 2 * M_PI * i / 90 ) ),
                     KiROUND( OUTER_RADIUS * std::sin( 2 * M_PI * i / 90 ) ) );

    const int hole = ring.NewHole();

    for( int i = 0; i < 90; i++ )
        ring.Append( KiROUND( INNER_RADIUS * std::cos( 2 * M_PI * i / 90 ) ),
                     KiROUND( INNER_RADIUS * std::sin( 2 * M_PI * i / 90 ) ), 0, hole );

    ring.Fracture();
    BOOST_REQUIRE_EQUAL( ring.HoleCount( 0 ), 0 ); // a seam and no hole, as KiCad holds it
    *zone->Outline() = ring;
    footprint->Add( zone );

    // The footprint's place is the footprint's own transform, which the zone's outline is relative to
    BOOST_REQUIRE( zone->GetBoardOutline().BBox().Centre() == place );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );

    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "ShapeBasedRegions6", "Data" );

    BOOST_REQUIRE_GT( data.size(), 24u );
    BOOST_CHECK_EQUAL( data[5], 56 );         // on the Keep-Out layer
    BOOST_CHECK_EQUAL( data[5 + 13 + 1], 1 ); // with one hole, the low byte of the hole count
    BOOST_CHECK_EQUAL( regionLayers( bytes ).size(), 1u );

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_keepout_ring" ), nullptr, &back );

    int found = 0;

    for( const FOOTPRINT* backFootprint : back->Footprints() )
    {
        for( const ZONE* backZone : backFootprint->Zones() )
        {
            if( !backZone->GetIsRuleArea() )
                continue;

            found++;
            const BOX2I box = backZone->GetBoardOutline().BBox();
            BOOST_CHECK_LT( std::abs( box.Centre().x - backFootprint->GetPosition().x ), 1000 );
            BOOST_CHECK_LT( std::abs( box.Centre().y - backFootprint->GetPosition().y ), 1000 );
            BOOST_CHECK_LT( std::abs( box.GetWidth() - 2 * OUTER_RADIUS ), 1000 );
        }
    }

    BOOST_CHECK_GE( found, 1 );
}


/// The same of the boards of the test data
BOOST_AUTO_TEST_CASE( StreamStructureOfTheTestData )
{
    const wxString        directory = wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "plugins" );
    std::vector<wxString> files = boardsIn( directory );
    int                   checked = 0;

    for( const wxString& file : files )
    {
        PCB_IO_ALTIUM_DESIGNER plugin;
        std::unique_ptr<BOARD> board;

        try
        {
            board = plugin.LoadBoard( file, nullptr );
        }
        catch( ... )
        {
            continue;
        }

        ALTIUM_PCBDOC_WRITER writer;
        checkStreamStructure( writer.Serialize( *board ), *board );

        if( ++checked >= 12 )
            break;
    }

    BOOST_CHECK_GT( checked, 0 );
}


BOOST_AUTO_TEST_CASE( BoardsInADirectory )
{
    const char* directory = std::getenv( "KICTIUM_PCBDOC_ROUNDTRIP_DIR" );

    if( !directory )
        return;

    std::vector<wxString>   files = boardsIn( wxString::FromUTF8( directory ) );
    std::map<wxString, int> losses;
    int                     unreadable = 0;
    int                     unwritable = 0;

    BOARD_COMPARISON total = roundTripBoards( files, losses, unreadable, unwritable,
                                              std::getenv( "KICTIUM_PCBDOC_VERBOSE" ) != nullptr, false );

    std::cout << "directory run: " << files.size() << " boards found, " << unreadable << " not read, " << unwritable
              << " not written" << std::endl;
    report( "total", total );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_EQUAL( unwritable, 0 );
}


/// KiCad draws a footprint's designator that keeps upright (the default) turned half a turn where it would read upside
/// down; Altium has no such property and draws the angle in the record, so on a board the record carries the angle
/// KiCad draws (#943). A mounting hole's designator at a local 180 degrees showed as "9d" in Altium.
BOOST_AUTO_TEST_CASE( FootprintTextKeptUprightIsWrittenAsDrawn )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );

    struct CASE
    {
        const wchar_t* reference;
        double         footprintDegrees;
        double         textDegrees;
        bool           keepUpright;
    };

    const std::vector<CASE> cases = { { L"P6", 0, 180, true },
                                      { L"P3", 0, 270, true },
                                      { L"P4", 90, 180, true },
                                      { L"P5", 0, 90, true },
                                      { L"P7", 0, 180, false } };

    for( size_t i = 0; i < cases.size(); i++ )
    {
        FOOTPRINT* footprint = addFootprint( *board, cases[i].reference, wxS( "HOLE" ),
                                             VECTOR2I( static_cast<int>( i ) * 8 * MM, 5 * MM ) );
        addPad( *footprint, wxS( "1" ), footprint->GetPosition(), PAD_ATTRIB::PTH, PAD_SHAPE::CIRCLE,
                VECTOR2I( 2 * MM, 2 * MM ), nullptr );
        footprint->SetOrientationDegrees( cases[i].footprintDegrees );
        footprint->Reference().SetTextAngleDegrees( cases[i].textDegrees );
        footprint->Reference().SetKeepUpright( cases[i].keepUpright );
        footprint->Reference().SetVisible( true );
        footprint->Value().SetVisible( false );
    }

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );

    ALTIUM_PCB_COMPOUND_FILE     file( bytes.data(), bytes.size() );
    std::map<uint32_t, wxString> noStrings;
    std::map<wxString, double>   written;

    if( const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Texts6", "Data" } ) )
    {
        ALTIUM_BINARY_PARSER reader( file, entry );

        while( reader.GetRemainingBytes() >= 4 )
        {
            ATEXT6 text( reader, noStrings );
            written[text.text] = text.rotation;
        }
    }

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        const wxString reference = footprint->GetReference();
        const double   drawn = EDA_ANGLE( footprint->Reference().GetDrawRotation() ).Normalize().AsDegrees();

        BOOST_REQUIRE_MESSAGE( written.count( reference ), reference << " not written" );
        BOOST_CHECK_MESSAGE( std::abs( EDA_ANGLE( written[reference], DEGREES_T ).Normalize().AsDegrees() - drawn )
                                     < 1e-6,
                             reference << " written at " << written[reference] << ", drawn at " << drawn );
    }

    // the cases themselves: two read upside down as stored, one is not kept upright
    BOOST_CHECK_SMALL( EDA_ANGLE( written[wxS( "P6" )], DEGREES_T ).Normalize().AsDegrees(), 1e-6 );
    BOOST_CHECK_SMALL( EDA_ANGLE( written[wxS( "P3" )], DEGREES_T ).Normalize().AsDegrees() - 90.0, 1e-6 );
    BOOST_CHECK_SMALL( EDA_ANGLE( written[wxS( "P7" )], DEGREES_T ).Normalize().AsDegrees() - 180.0, 1e-6 );
}


// ---- Against the board Altium Designer itself wrote (#940) ----------------------------------------------------------
//
// qa/data/pcb/plugins/altium/altium-authored/ref-two-tracks.PcbDoc is a new default board with two horizontal tracks on
// the top layer, at the default width, with no components and no nets. The case writes the same design and compares
// what must be the same; each field left out is named with the reason.

namespace
{

/// The board Altium's file holds: two tracks of 10 mil on the top layer, and no net
std::unique_ptr<BOARD> boardOfTwoTracks()
{
    auto board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    for( int i = 0; i < 2; i++ )
    {
        PCB_TRACK* track = new PCB_TRACK( board.get() );
        track->SetLayer( F_Cu );
        track->SetStart( VECTOR2I( 10 * MM, ( 10 + 5 * i ) * MM ) );
        track->SetEnd( VECTOR2I( 20 * MM, ( 10 + 5 * i ) * MM ) );
        track->SetWidth( 254000 );
        board->Add( track );
    }

    return board;
}


/// The storages of primitives that this board holds none of (and the lists beside them): Altium writes each as a count
/// of nought and an empty stream, in any board, and so does the writer
const std::vector<std::string> STORAGES_OF_NOTHING_AS_ALTIUM_WRITES_THEM = {
    "Arcs6",
    "ComponentBodies6",
    "Components6",
    "Connections6",
    "Coordinates6",
    "DifferentialPairs6",
    "Dimensions6",
    "EmbeddedBoards6",
    "Embeddeds6",
    "ExtendedPrimitiveInformation",
    "Fills6",
    "FromTos6",
    "Models",
    "ModelsNoEmbed",
    "Nets6",
    "PadViaLibraryLinks",
    "Pads6",
    "PinPairsSection",
    "Polygons6",
    "Regions6",
    "ShapeBasedComponentBodies6",
    "ShapeBasedRegions6",
    "SmartUnions",
    "Texts6",
    "Textures",
    "Vias6",
    "WaivedViolations",
    "WideStrings6",
};


std::vector<uint8_t> boardWritten()
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    return ALTIUM_PCBDOC_WRITER().Serialize( *board );
}

} // namespace


/// The streams the writer makes of the board of two tracks are streams Altium's has, and the ones that hold no
/// primitive are the same bytes
BOOST_AUTO_TEST_CASE( BoardOfTwoTracksIsAltiumsOwn )
{
    const std::vector<uint8_t>      bytes = boardWritten();
    ALTIUM_COMPOUND_FILE            ours( bytes.data(), bytes.size() );
    ALTIUM_AUTHORED::REFERENCE_FILE altium( "ref-two-tracks.PcbDoc" );

    const ALTIUM_AUTHORED::LISTING ourListing = ALTIUM_AUTHORED::ListingOf( ours );
    const ALTIUM_AUTHORED::LISTING altiumListing = ALTIUM_AUTHORED::ListingOf( altium.m_file );

    // Every stream the writer makes, Altium makes (the other way round is BoardHasEveryStreamOfAltiums)
    for( const std::string& path : ourListing.m_streams )
        BOOST_CHECK_MESSAGE( altiumListing.m_streams.count( path ), path << " is not a stream of Altium's" );

    for( const std::string& storage : STORAGES_OF_NOTHING_AS_ALTIUM_WRITES_THEM )
    {
        for( const std::string& stream : { "/Header", "/Data" } )
            BOOST_CHECK_MESSAGE( ALTIUM_AUTHORED::StreamBytes( ours, storage + stream )
                                         == ALTIUM_AUTHORED::StreamBytes( altium.m_file, storage + stream ),
                                 storage + stream << " is not what Altium writes" );
    }

    // The second file header and the file's first: the title and version are fixed; the last 38 bytes of the second
    // are the board's own GUID in braces, drawn at random for every board
    BOOST_CHECK( ALTIUM_AUTHORED::StreamBytes( ours, "FileHeader" )
                 == ALTIUM_AUTHORED::StreamBytes( altium.m_file, "FileHeader" ) );

    const std::vector<uint8_t> ourHeaderSix = ALTIUM_AUTHORED::StreamBytes( ours, "FileHeaderSix" );
    const std::vector<uint8_t> altiumHeaderSix = ALTIUM_AUTHORED::StreamBytes( altium.m_file, "FileHeaderSix" );
    BOOST_REQUIRE_EQUAL( ourHeaderSix.size(), altiumHeaderSix.size() );
    BOOST_REQUIRE_GT( ourHeaderSix.size(), 38u );
    BOOST_CHECK( std::equal( ourHeaderSix.begin(), ourHeaderSix.end() - 38, altiumHeaderSix.begin() ) );

    // The two tracks: a record each of 49 bytes after its type and length, and the count in the header
    BOOST_CHECK( ALTIUM_AUTHORED::StreamBytes( ours, "Tracks6/Header" )
                 == ALTIUM_AUTHORED::StreamBytes( altium.m_file, "Tracks6/Header" ) );

    const std::vector<uint8_t> ourTracks = ALTIUM_AUTHORED::StreamBytes( ours, "Tracks6/Data" );
    const std::vector<uint8_t> altiumTracks = ALTIUM_AUTHORED::StreamBytes( altium.m_file, "Tracks6/Data" );
    BOOST_REQUIRE_EQUAL( ourTracks.size(), altiumTracks.size() );

    size_t at = 0;

    for( int i = 0; i < 2; i++ )
    {
        BOOST_REQUIRE_LT( at, ourTracks.size() );

        // The record's type (a track, 4), the length of its block, and its block but for the track's end points
        // (bytes 13 to 28 of the block: where the author laid the track)
        BOOST_CHECK_EQUAL( ourTracks[at], 4 );
        BOOST_CHECK_EQUAL( ourTracks[at], altiumTracks[at] );
        BOOST_CHECK_EQUAL( ALTIUM_AUTHORED::U32At( ourTracks, at + 1 ), 49u );
        BOOST_CHECK_EQUAL( ALTIUM_AUTHORED::U32At( altiumTracks, at + 1 ), 49u );

        const size_t block = at + 5;
        BOOST_REQUIRE_LE( block + 49, ourTracks.size() );
        BOOST_CHECK(
                std::equal( ourTracks.begin() + block, ourTracks.begin() + block + 13, altiumTracks.begin() + block ) );
        BOOST_CHECK( std::equal( ourTracks.begin() + block + 29, ourTracks.begin() + block + 49,
                                 altiumTracks.begin() + block + 29 ) );
        at = block + 49;
    }

    BOOST_CHECK_EQUAL( at, ourTracks.size() );
}


namespace
{
/// The properties of a board's record (Board6), by key
std::map<std::string, std::string> boardPropertiesOf( const ALTIUM_COMPOUND_FILE& aFile )
{
    const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( aFile, "Board6/Data" );
    size_t                     at = 0;

    return ALTIUM_AUTHORED::PropertiesOf( ALTIUM_AUTHORED::BlocksAt( data, at, 1 ).at( 0 ) );
}


/// The keys of a board's record that say how its layers are named, enabled and shown: each layer's name and whether
/// a mechanical layer is enabled, in the layer table, the V9 stack and cache and the V8 stack; the toggles; the layer
/// sets
const std::regex
        LAYER_KEYS( R"(LAYER\d+(NAME|MECHENABLED)|V9_(STACK|CACHE)_LAYER\d+_(NAME|MECHENABLED))"
                    R"(|LAYER_V8_\d+(NAME|MECHENABLED)|TOGGLELAYERS|LAYERSET\d+(NAME|LAYERS|ACTIVELAYER\.7))" );
} // namespace


/// The layers of the board of two tracks are named, enabled and shown as in Altium's own board: Top Layer, Top Overlay
/// and the rest where the user named none, and Mechanical 1 enabled but hidden, as in a new board. Altium reads
/// V9_CACHE_LAYER69_MECHENABLED for the layer tabs: with it FALSE it shows the copper tabs only; the view configuration
/// (2DCONFIG*, 3DCONFIG*) and SHOWSIGNALLAYERSONLY have no part in them, so the writer writes none (#969).
BOOST_AUTO_TEST_CASE( BoardOfTwoTracksHasAltiumsLayersAndView )
{
    const std::vector<uint8_t>      bytes = boardWritten();
    ALTIUM_COMPOUND_FILE            file( bytes.data(), bytes.size() );
    ALTIUM_AUTHORED::REFERENCE_FILE altium( "ref-two-tracks.PcbDoc" );

    const std::map<std::string, std::string> ours = boardPropertiesOf( file );
    const std::map<std::string, std::string> altiums = boardPropertiesOf( altium.m_file );

    size_t compared = 0;

    for( const auto& [key, value] : altiums )
    {
        if( !std::regex_match( key, LAYER_KEYS ) )
            continue;

        compared++;
        auto found = ours.find( key );
        BOOST_CHECK_MESSAGE( found != ours.end() && found->second == value,
                             key << " is " << ( found == ours.end() ? std::string( "missing" ) : found->second )
                                 << ", Altium's is " << value );
    }

    for( const auto& [key, value] : ours )
    {
        if( std::regex_match( key, LAYER_KEYS ) )
            BOOST_CHECK_MESSAGE( altiums.count( key ), key << " is not a key of Altium's" );
    }

    // The layer table's 82 names, the stack's 9, the cache's and the V8 stack's: enough that the check means something
    BOOST_CHECK_GT( compared, 300u );
    BOOST_CHECK_EQUAL( ours.at( "LAYER1NAME" ), "Top Layer" );
    BOOST_CHECK_EQUAL( ours.at( "LAYER57MECHENABLED" ), "TRUE" );
    BOOST_CHECK_EQUAL( ours.at( "V9_CACHE_LAYER69_NAME" ), "Mechanical 1" );
    BOOST_CHECK_EQUAL( ours.at( "V9_CACHE_LAYER69_MECHENABLED" ), "TRUE" );
}


/// A layer the user named keeps that name, the others have Altium's, and a mechanical layer that stands for a KiCad
/// technical layer is named by its kind (#969)
BOOST_AUTO_TEST_CASE( AUserNamedLayerKeepsItsNameAndAKindLayerIsNamedByItsKind )
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    board->SetLayerName( F_Cu, wxS( "top_layer" ) );

    PCB_SHAPE* courtyard = new PCB_SHAPE( board.get(), SHAPE_T::SEGMENT );
    courtyard->SetLayer( F_CrtYd );
    courtyard->SetStart( VECTOR2I( 10 * MM, 20 * MM ) );
    courtyard->SetEnd( VECTOR2I( 20 * MM, 20 * MM ) );
    courtyard->SetWidth( 50000 );
    board->Add( courtyard );

    const std::vector<uint8_t>               bytes = ALTIUM_PCBDOC_WRITER().Serialize( *board );
    ALTIUM_COMPOUND_FILE                     file( bytes.data(), bytes.size() );
    const std::map<std::string, std::string> properties = boardPropertiesOf( file );

    BOOST_CHECK_EQUAL( properties.at( "LAYER1NAME" ), "top_layer" );
    BOOST_CHECK_EQUAL( properties.at( "LAYER32NAME" ), "Bottom Layer" );
    BOOST_CHECK_EQUAL( properties.at( "LAYER33NAME" ), "Top Overlay" );

    // The courtyard takes the first mechanical layer that is left, Mechanical 1, which is shown as it is used
    BOOST_CHECK_EQUAL( properties.at( "LAYER57NAME" ), "Top Courtyard" );
    BOOST_CHECK_EQUAL( properties.at( "LAYER57MECHKIND" ), "CourtyardTop" );
    BOOST_CHECK_EQUAL( properties.at( "LAYER57MECHENABLED" ), "TRUE" );
    BOOST_CHECK_EQUAL( properties.at( "TOGGLELAYERS" ).at( 56 ), '1' );

    // The stack names the same layers the same way
    std::map<std::string, std::string> stackNames; // by LAYERID

    for( int i = 0; properties.count( "V9_STACK_LAYER" + std::to_string( i ) + "_ID" ); i++ )
    {
        const std::string prefix = "V9_STACK_LAYER" + std::to_string( i ) + "_";
        stackNames[properties.at( prefix + "LAYERID" )] = properties.at( prefix + "NAME" );
    }

    BOOST_CHECK_EQUAL( stackNames["16777217"], "top_layer" );   // the top layer
    BOOST_CHECK_EQUAL( stackNames["16973830"], "Top Overlay" ); // the top overlay
}


namespace
{
void addLine( BOARD& aBoard, PCB_LAYER_ID aLayer )
{
    PCB_SHAPE* line = new PCB_SHAPE( &aBoard, SHAPE_T::SEGMENT );
    line->SetLayer( aLayer );
    line->SetStart( VECTOR2I( 10 * MM, 20 * MM ) );
    line->SetEnd( VECTOR2I( 20 * MM, 20 * MM ) );
    line->SetWidth( 50000 );
    aBoard.Add( line );
}


std::map<std::string, std::string> propertiesWritten( BOARD& aBoard )
{
    const std::vector<uint8_t> bytes = ALTIUM_PCBDOC_WRITER().Serialize( aBoard );
    ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );

    return boardPropertiesOf( file );
}


/// The kind of the mechanical layer that \a aProperties names "MECHANICAL13"; empty for one with none
std::string kindOf( const std::map<std::string, std::string>& aProperties, const std::string& aMechanical )
{
    const int number = 56 + std::stoi( aMechanical.substr( std::string( "MECHANICAL" ).size() ) );
    auto      found = aProperties.find( "LAYER" + std::to_string( number ) + "MECHKIND" );

    return found == aProperties.end() ? std::string() : found->second;
}


/// The kinds of each pair of mechanical layers a board declares, front and back
std::set<std::pair<std::string, std::string>> pairedKinds( const std::map<std::string, std::string>& aProperties )
{
    std::set<std::pair<std::string, std::string>> kinds;

    for( int i = 0; aProperties.count( "MECHPAIR" + std::to_string( i ) + "L1" ); i++ )
    {
        const std::string prefix = "MECHPAIR" + std::to_string( i );
        kinds.emplace( kindOf( aProperties, aProperties.at( prefix + "L1" ) ),
                       kindOf( aProperties, aProperties.at( prefix + "L2" ) ) );
    }

    return kinds;
}
} // namespace


/// The two sides of the assembly, courtyard and glue drawing are declared as pairs, as Altium's own board declares
/// them, so that Altium moves the drawing of a component it flips; one side drawn is enough, and the other is there,
/// enabled and shown, with nothing on it (#989)
BOOST_AUTO_TEST_CASE( TheSidesOfADrawingAreALayerPair )
{
    using KINDS = std::set<std::pair<std::string, std::string>>;

    const std::string path =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24847/PCB1.PcbDoc"; // a board made in Altium
    ALTIUM_COMPOUND_FILE altium( wxString::FromUTF8( path ) );

    BOOST_CHECK( pairedKinds( boardPropertiesOf( altium ) )
                 == ( KINDS{ { "AssemblyTop", "AssemblyBottom" }, { "CourtyardTop", "CourtyardBottom" } } ) );

    // Nothing drawn: no pair, and no layer for one
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    BOOST_CHECK( !propertiesWritten( *board ).count( "MECHPAIR0L1" ) );

    // One side of each, a front one or a back one
    addLine( *board, F_Fab );
    addLine( *board, B_CrtYd );
    addLine( *board, F_Adhes );

    const std::map<std::string, std::string> properties = propertiesWritten( *board );

    BOOST_CHECK( pairedKinds( properties )
                 == ( KINDS{ { "AssemblyTop", "AssemblyBottom" },
                             { "CourtyardTop", "CourtyardBottom" },
                             { "GluePointsTop", "GluePointsBottom" } } ) );

    size_t used = 0;

    for( int number = 57; number <= 62; number++ )
    {
        const std::string layer = std::to_string( number );
        const std::string cache = "V9_CACHE_LAYER" + std::to_string( number + 12 ); // Mechanical 1 is entry 69

        BOOST_CHECK_EQUAL( properties.at( "LAYER" + layer + "MECHENABLED" ), "TRUE" );
        BOOST_CHECK_EQUAL( properties.at( "TOGGLELAYERS" ).at( number - 1 ), '1' );
        BOOST_CHECK_EQUAL( properties.at( cache + "_MECHENABLED" ), "TRUE" );
        used += properties.at( cache + "_USEDBYPRIMS" ) == "TRUE" ? 1 : 0;
    }

    BOOST_CHECK_EQUAL( used, 3u ); // the sides something is on
    BOOST_CHECK_EQUAL( properties.at( "LAYER63MECHENABLED" ), "FALSE" );
}


/// The front layer of a pair has the lower number, as in every board made in Altium that the test data holds, whichever
/// side is drawn on and whatever else is (#989)
BOOST_AUTO_TEST_CASE( TheFrontOfAPairHasTheLowerNumber )
{
    const auto numberOf = []( const std::string& aMechanical )
    {
        return std::stoi( aMechanical.substr( std::string( "MECHANICAL" ).size() ) );
    };

    const std::vector<PCB_LAYER_ID> layers = { F_Fab, B_Fab, F_CrtYd, B_CrtYd, F_Adhes, B_Adhes, Cmts_User, User_2 };

    // Every choice of these layers to draw on
    for( unsigned drawn = 1; drawn < ( 1u << layers.size() ); drawn++ )
    {
        std::unique_ptr<BOARD> board = boardOfTwoTracks();
        size_t                 expected = 0;

        for( size_t i = 0; i < layers.size(); i++ )
        {
            if( drawn & ( 1u << i ) )
                addLine( *board, layers[i] );

            if( i < 6 && i % 2 == 0 && ( drawn & ( 3u << i ) ) )
                expected++;
        }

        const std::map<std::string, std::string> properties = propertiesWritten( *board );
        size_t                                   declared = 0;

        for( ; properties.count( "MECHPAIR" + std::to_string( declared ) + "L1" ); declared++ )
        {
            const std::string prefix = "MECHPAIR" + std::to_string( declared );
            BOOST_CHECK_LT( numberOf( properties.at( prefix + "L1" ) ), numberOf( properties.at( prefix + "L2" ) ) );
        }

        BOOST_CHECK_EQUAL( declared, expected );
    }
}


/// Altium keeps the mechanical pairs right after the copper ones (#989)
BOOST_AUTO_TEST_CASE( TheMechanicalPairsFollowTheCopperOnes )
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    addLine( *board, F_CrtYd );

    const std::vector<uint8_t> bytes = ALTIUM_PCBDOC_WRITER().Serialize( *board );
    ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( file, "Board6/Data" );
    const std::string          text( data.begin(), data.end() );
    const size_t               pair = text.find( "|MECHPAIR0L1=MECHANICAL1|MECHPAIR0L2=MECHANICAL2|TOGGLELAYERS=" );

    BOOST_REQUIRE( pair != std::string::npos );
    BOOST_CHECK( text.rfind( "|LAYERPAIR0SUBSTACK_0=", pair ) == text.rfind( '|', pair - 1 ) );
}


/// Two User layers the board pairs are a pair of the mechanical layers of their numbers, whichever is drawn on, and a
/// layer with a kind leaves the number of the other one free (#989)
BOOST_AUTO_TEST_CASE( UserLayersTheBoardPairsAreALayerPair )
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    board->SetEnabledLayers( board->GetEnabledLayers() | LSET( { User_1, User_2, User_3 } ) );
    BOOST_REQUIRE( board->SetLayerType( User_1, LT_FRONT ) );
    BOOST_REQUIRE( board->SetLayerType( User_2, LT_BACK ) );
    BOOST_REQUIRE( board->SetLayerName( User_1, wxS( "Front.Glue" ) ) );
    BOOST_REQUIRE( board->SetLayerName( User_2, wxS( "Back.Glue" ) ) );
    BOOST_REQUIRE_EQUAL( board->FlipLayer( User_1 ), User_2 );

    addLine( *board, User_2 );
    addLine( *board, User_3 ); // not one of a pair
    addLine( *board, Cmts_User );

    const std::map<std::string, std::string> properties = propertiesWritten( *board );

    BOOST_CHECK_EQUAL( properties.at( "MECHPAIR0L1" ), "MECHANICAL1" );
    BOOST_CHECK_EQUAL( properties.at( "MECHPAIR0L2" ), "MECHANICAL2" );
    BOOST_CHECK( !properties.count( "MECHPAIR1L1" ) );
    BOOST_CHECK_EQUAL( properties.at( "LAYER57NAME" ), "Front.Glue" );
    BOOST_CHECK_EQUAL( properties.at( "LAYER60MECHKIND" ), "AssemblyNotes" );
}


/// With every mechanical layer used there is none for the other side of a pair: the pair is left out, and each layer
/// something is on keeps one (#989)
BOOST_AUTO_TEST_CASE( APairThatDoesNotFitIsLeftOutAndMovesNothing )
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    const LSET users( { User_1, User_2, User_3, User_4, User_5, User_6, User_7, User_8, User_9, User_10, User_11,
                        User_12, User_13, User_14 } );

    board->SetEnabledLayers( board->GetEnabledLayers() | users );

    for( PCB_LAYER_ID layer : users.Seq() )
        addLine( *board, layer );

    addLine( *board, F_Fab );

    // One is left: it goes to the other side
    std::map<std::string, std::string> properties = propertiesWritten( *board );
    BOOST_CHECK_EQUAL( properties.at( "LAYER71MECHKIND" ), "AssemblyTop" );
    BOOST_CHECK_EQUAL( properties.at( "LAYER72MECHKIND" ), "AssemblyBottom" );
    BOOST_CHECK_EQUAL( pairedKinds( properties ).size(), 1u );

    const auto undeclared = []( BOARD& aBoard )
    {
        ALTIUM_PCBDOC_WRITER writer;
        writer.Serialize( aBoard );

        auto loss = writer.GetLosses().find( AltiumPcbLossText( ALTIUM_PCB_LOSS::LAYER_PAIR_NOT_DECLARED ) );
        return loss == writer.GetLosses().end() ? 0 : loss->second;
    };

    BOOST_CHECK_EQUAL( undeclared( *board ), 0 );

    // The courtyard's drawing takes it, and the pairs of both have no other side
    addLine( *board, F_CrtYd );
    properties = propertiesWritten( *board );

    std::set<std::string> kinds;

    for( int number = 57; number <= 72; number++ )
    {
        if( properties.count( "LAYER" + std::to_string( number ) + "MECHKIND" ) )
            kinds.insert( properties.at( "LAYER" + std::to_string( number ) + "MECHKIND" ) );
    }

    BOOST_CHECK( kinds == ( std::set<std::string>{ "AssemblyTop", "CourtyardTop" } ) );
    BOOST_CHECK( !properties.count( "MECHPAIR0L1" ) );
    BOOST_CHECK_EQUAL( undeclared( *board ), 2 ); // reported, one for each pair
}


/// Two User layers the board pairs come back as the same pair, and the board that was read writes that pair again:
/// by names that match, at any distance and with either one first, and by being next to each other (#991)
BOOST_AUTO_TEST_CASE( PairedUserLayersReadBackPaired )
{
    struct CASE
    {
        PCB_LAYER_ID m_front;
        PCB_LAYER_ID m_back;
        wxString     m_frontName;
        wxString     m_backName;
    };

    const std::vector<CASE> cases = {
        { User_2, User_7, wxS( "Front.Glue" ), wxS( "Back.Glue" ) },
        { User_7, User_2, wxS( "Front.Glue" ), wxS( "Back.Glue" ) },
        { User_4, User_5, wxS( "Glue Top" ), wxS( "Glue Bottom" ) },
    };

    const auto pairOf = []( BOARD& aBoard )
    {
        const std::map<std::string, std::string> properties = propertiesWritten( aBoard );
        BOOST_CHECK( !properties.count( "MECHPAIR1L1" ) );
        return properties.count( "MECHPAIR0L1" ) ? properties.at( "MECHPAIR0L1" ) + " " + properties.at( "MECHPAIR0L2" )
                                                 : std::string( "none" );
    };

    for( const CASE& testCase : cases )
    {
        BOOST_TEST_CONTEXT( testCase.m_frontName << " on " << LSET::Name( testCase.m_front ) )
        {
            std::unique_ptr<BOARD> board = boardOfTwoTracks();
            board->SetEnabledLayers( board->GetEnabledLayers() | LSET( { testCase.m_front, testCase.m_back } ) );
            board->SetLayerType( testCase.m_front, LT_FRONT );
            board->SetLayerType( testCase.m_back, LT_BACK );
            board->SetLayerName( testCase.m_front, testCase.m_frontName );
            board->SetLayerName( testCase.m_back, testCase.m_backName );
            BOOST_REQUIRE_EQUAL( board->FlipLayer( testCase.m_front ), testCase.m_back );
            addLine( *board, testCase.m_front ); // one side drawn is enough

            std::unique_ptr<BOARD>  back;
            std::map<wxString, int> losses;
            roundTripBoard( *board, wxS( "kictium_pcbdoc_user_pair" ), &losses, &back );
            BOOST_REQUIRE( back );

            BOOST_CHECK_EQUAL( back->FlipLayer( testCase.m_front ), testCase.m_back );
            BOOST_CHECK_EQUAL( back->FlipLayer( testCase.m_back ), testCase.m_front );
            BOOST_CHECK( back->GetLayerType( testCase.m_front ) == LT_FRONT );
            BOOST_CHECK( back->GetLayerType( testCase.m_back ) == LT_BACK );
            BOOST_CHECK_EQUAL( back->GetLayerName( testCase.m_front ), testCase.m_frontName );
            BOOST_CHECK_EQUAL( back->GetLayerName( testCase.m_back ), testCase.m_backName );

            BOOST_CHECK( pairOf( *board ) != "none" );
            BOOST_CHECK_EQUAL( pairOf( *back ), pairOf( *board ) );
        }
    }
}


/// A layer something is on takes the number a User layer's other side would have, when no other is left (#989)
BOOST_AUTO_TEST_CASE( AUsedLayerComesBeforeTheOtherSideOfAUserLayer )
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    const LSET users( { User_1, User_3, User_4, User_5, User_6, User_7, User_8, User_9, User_10, User_11, User_12,
                        User_13, User_14, User_15, User_16 } );

    board->SetEnabledLayers( board->GetEnabledLayers() | users | LSET( { User_2 } ) );
    board->SetLayerType( User_1, LT_FRONT );
    board->SetLayerType( User_2, LT_BACK );
    board->SetLayerName( User_1, wxS( "Front.Glue" ) );
    board->SetLayerName( User_2, wxS( "Back.Glue" ) );
    BOOST_REQUIRE_EQUAL( board->FlipLayer( User_1 ), User_2 );

    for( PCB_LAYER_ID layer : users.Seq() )
        addLine( *board, layer );

    addLine( *board, Cmts_User );

    const std::map<std::string, std::string> properties = propertiesWritten( *board );

    BOOST_CHECK_EQUAL( properties.at( "LAYER58MECHKIND" ), "AssemblyNotes" );
    BOOST_CHECK( !properties.count( "MECHPAIR0L1" ) );
}


/// The pairs come back as the layers they were: KiCad pairs its own technical layers, so nothing drawn moves, and the
/// other side comes back with nothing on it (#989)
BOOST_AUTO_TEST_CASE( PairedLayersReadBackWhereTheyWere )
{
    // The board of the other round trips, which reads back with no difference
    std::unique_ptr<BOARD>  board = syntheticBoard();
    std::unique_ptr<BOARD>  back;
    std::map<wxString, int> losses;

    addLine( *board, F_Fab );
    addLine( *board, B_CrtYd );
    addLine( *board, F_Adhes );

    const auto drawnOn = []( const BOARD& aBoard, PCB_LAYER_ID aLayer )
    {
        return std::ranges::count_if( aBoard.Drawings(),
                                      [&]( const BOARD_ITEM* aItem )
                                      {
                                          return aItem->GetLayer() == aLayer;
                                      } );
    };

    BOARD_COMPARISON result = roundTripBoard( *board, wxS( "kictium_pcbdoc_pairs" ), &losses, &back );
    BOOST_CHECK_EQUAL( result.DifferenceCount(), 0 );
    BOOST_REQUIRE( back );

    for( PCB_LAYER_ID layer : { F_Fab, B_CrtYd, F_Adhes } )
        BOOST_CHECK_GE( drawnOn( *board, layer ), 1 );

    for( PCB_LAYER_ID layer : { F_Fab, B_Fab, F_CrtYd, B_CrtYd, F_Adhes, B_Adhes } )
        BOOST_CHECK_EQUAL( drawnOn( *back, layer ), drawnOn( *board, layer ) );
}


/// A board writes a footprint's value as the component's comment, on the value's layer: a value on F.Fab, with nothing
/// else there, still gives the board Top Assembly (a library, which writes no value, does not claim the layer: #969)
BOOST_AUTO_TEST_CASE( ABoardsCommentClaimsTheValuesLayer )
{
    std::unique_ptr<BOARD> board = boardOfTwoTracks();
    FOOTPRINT*             footprint = addFootprint( *board, wxS( "U1" ), wxS( "Part" ), VECTOR2I( 30 * MM, 30 * MM ) );
    BOOST_REQUIRE_EQUAL( footprint->Value().GetLayer(), F_Fab );

    const std::vector<uint8_t>               bytes = ALTIUM_PCBDOC_WRITER().Serialize( *board );
    ALTIUM_COMPOUND_FILE                     file( bytes.data(), bytes.size() );
    const std::map<std::string, std::string> properties = boardPropertiesOf( file );

    bool hasTopAssembly = false;

    for( int number = 57; number <= 72; number++ )
    {
        auto kind = properties.find( "LAYER" + std::to_string( number ) + "MECHKIND" );
        hasTopAssembly |= kind != properties.end() && kind->second == "AssemblyTop";
    }

    BOOST_CHECK( hasTopAssembly );
}


/// A board with no outline opens empty in Altium, which shows what the board shape holds, and shows a board of
/// negative coordinates nowhere: the writer shifts it into the positive quadrant as it does a board with an outline,
/// writes a shape of the items' box and a margin, and says so in its report (#967)
BOOST_AUTO_TEST_CASE( BoardWithNoOutlineGetsAShapeAndIsShifted )
{
    std::unique_ptr<BOARD>     board = boardOfTwoTracks();
    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );

    // The report says the shape was generated
    BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::BOARD_SHAPE_GENERATED ) ), 1u );

    // The shape: the four corners and the closing vertex, a thousand mil from the origin at its lower left, and the
    // items' box (10 to 20 mm wide, 10 to 15 mm high) with 2 mm around it
    const std::vector<uint8_t> boardData = ALTIUM_AUTHORED::StreamBytes( file, "Board6/Data" );
    const auto                 shape = propertiesAt( boardData, 4, u32At( boardData, 0 ) );

    BOOST_CHECK_GE( std::stod( shape.at( "SHEETX" ) ), 0.0 );
    BOOST_CHECK_GE( std::stod( shape.at( "SHEETY" ) ), 0.0 );
    BOOST_REQUIRE( shape.count( "VX4" ) );
    BOOST_CHECK( !shape.count( "VX5" ) );
    BOOST_CHECK_EQUAL( shape.at( "VX0" ), shape.at( "VX4" ) );
    BOOST_CHECK_EQUAL( shape.at( "VY0" ), shape.at( "VY4" ) );

    double lowX = 1e9, highX = -1e9, lowY = 1e9, highY = -1e9;

    for( int i = 0; i < 4; i++ )
    {
        const double x = std::stod( shape.at( "VX" + std::to_string( i ) ) );
        const double y = std::stod( shape.at( "VY" + std::to_string( i ) ) );
        lowX = std::min( lowX, x );
        highX = std::max( highX, x );
        lowY = std::min( lowY, y );
        highY = std::max( highY, y );
    }

    const double mmInMils = 1000.0 / 25.4;
    BOOST_CHECK_CLOSE( lowX, 1000.0, 0.01 );
    BOOST_CHECK_CLOSE( lowY, 1000.0, 0.01 );
    BOOST_CHECK_CLOSE( highX - lowX, ( 10.0 + 2 * 2.0 + 0.254 ) * mmInMils, 0.1 );
    BOOST_CHECK_CLOSE( highY - lowY, ( 5.0 + 2 * 2.0 + 0.254 ) * mmInMils, 0.1 );

    // Both tracks lie inside the shape, in the positive quadrant: a track's end points are the 32-bit integers at
    // bytes 13 to 28 of its block, after the type and the length, in a ten-thousandth of a mil
    const std::vector<uint8_t> tracks = ALTIUM_AUTHORED::StreamBytes( file, "Tracks6/Data" );
    size_t                     at = 0;
    int                        seen = 0;

    while( at < tracks.size() )
    {
        BOOST_REQUIRE_LE( at + 5 + 29, tracks.size() );
        const size_t block = at + 5;

        for( size_t corner = 13; corner < 29; corner += 4 )
        {
            const double mils = static_cast<int32_t>( ALTIUM_AUTHORED::U32At( tracks, block + corner ) ) / 10000.0;

            BOOST_CHECK_GE( mils, 1000.0 );
            BOOST_CHECK_LE( mils, corner % 8 == 5 ? highX : highY );
        }

        at = block + ALTIUM_AUTHORED::U32At( tracks, at + 1 );
        seen++;
    }

    BOOST_CHECK_EQUAL( seen, 2 );
}


/// A board with an outline is written as it was, with no shape generated; so is a board with nothing on it
BOOST_AUTO_TEST_CASE( BoardWithAnOutlineOrNothingGetsNoGeneratedShape )
{
    {
        std::unique_ptr<BOARD> board = boardOfTwoTracks();
        PCB_SHAPE*             edge = new PCB_SHAPE( board.get(), SHAPE_T::RECTANGLE );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( VECTOR2I( 0, 0 ) );
        edge->SetEnd( VECTOR2I( 30 * MM, 30 * MM ) );
        board->Add( edge );

        ALTIUM_PCBDOC_WRITER writer;
        writer.Serialize( *board );
        BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::BOARD_SHAPE_GENERATED ) ),
                           0u );
    }

    {
        BOARD                board;
        ALTIUM_PCBDOC_WRITER writer;
        writer.Serialize( board );
        BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::BOARD_SHAPE_GENERATED ) ),
                           0u );
    }
}


namespace
{

/// A directory of model files for one test, removed with the object
struct MODEL_DIRECTORY
{
    explicit MODEL_DIRECTORY( const wxString& aName ) :
            m_path( wxFileName( wxFileName::GetTempDir(), aName ).GetFullPath() )
    {
        wxFileName::Rmdir( m_path, wxPATH_RMDIR_RECURSIVE );
        BOOST_REQUIRE( wxFileName::Mkdir( m_path ) );
    }

    ~MODEL_DIRECTORY() { wxFileName::Rmdir( m_path, wxPATH_RMDIR_RECURSIVE ); }

    wxString Add( const wxString& aName, const std::string& aContent ) const
    {
        const wxString path = wxFileName( m_path, aName ).GetFullPath();
        std::ofstream  file( path.fn_str(), std::ios::binary );
        file << aContent;
        return path;
    }

    wxString m_path;
};


std::string stepContent( const std::string& aName )
{
    return "ISO-10303-21;\nHEADER;\n/* " + aName + " */\nENDSEC;\nDATA;\nENDSEC;\nEND-ISO-10303-21;\n";
}


/// A footprint of one pad and one linked model, on \a aBoard
FOOTPRINT* addPartWithModel( BOARD& aBoard, const wxString& aReference, const wxString& aLink,
                             const VECTOR2I& aPosition, bool aIsFlipped )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetFPID( LIB_ID( wxS( "test" ), aReference ) );
    footprint->SetReference( aReference );
    footprint->SetPosition( aPosition );

    PAD* pad = new PAD( footprint );
    pad->SetAttribute( PAD_ATTRIB::SMD );
    pad->SetLayerSet( PAD::SMDMask() );
    pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::RECTANGLE );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( MM, MM ) );
    pad->SetPosition( aPosition );
    pad->SetNumber( wxS( "1" ) );
    footprint->Add( pad );

    FP_3DMODEL model;
    model.m_Filename = aLink;
    footprint->Models().push_back( model );

    if( aIsFlipped )
        footprint->Flip( aPosition, FLIP_DIRECTION::LEFT_RIGHT );

    footprint->SetOrientationDegrees( 30 );
    aBoard.Add( footprint );
    return footprint;
}


/// The number of times \a aText occurs in \a aBytes
size_t occurrences( const std::vector<uint8_t>& aBytes, const std::string& aText )
{
    const std::string bytes( aBytes.begin(), aBytes.end() );
    size_t            count = 0;

    for( size_t at = bytes.find( aText ); at != std::string::npos; at = bytes.find( aText, at + 1 ) )
        count++;

    return count;
}

} // namespace


/// A board's linked models are found as a library's are and embedded, one copy for each STEP file however many
/// footprints use it, and read back with their places and turns (#1184)
BOOST_AUTO_TEST_CASE( LinkedModelsOfABoardAreEmbeddedOnceForEachStepFile )
{
    MODEL_DIRECTORY directory( wxS( "kictium_1184_linked" ) );
    directory.Add( wxS( "resistor.step" ), stepContent( "resistor" ) );
    directory.Add( wxS( "capacitor.step" ), stepContent( "capacitor" ) );
    directory.Add( wxS( "capacitor.wrl" ), "#VRML V2.0 utf8\n" );
    directory.Add( wxS( "kictium_1184.kicad_pro" ), "{}\n" );

    SETTINGS_MANAGER settingsManager;
    settingsManager.LoadProject( wxFileName( directory.m_path, wxS( "kictium_1184.kicad_pro" ) ).GetFullPath() );
    PROJECT& project = settingsManager.Prj();
    project.GetTextVars()[wxS( "KICTIUM_1184_VARIABLE" )] = directory.m_path;

    const wxString variable = wxS( "KICAD10_3DMODEL_DIR" );
    wxString       previous;
    const bool     hadVariable = wxGetEnv( variable, &previous );
    wxSetEnv( variable, directory.m_path );

    BOARD board;
    board.SetProject( &project );

    // One STEP file under four kinds of link, on both sides
    FOOTPRINT* r1 = addPartWithModel( board, wxS( "R1" ), wxS( "${KIPRJMOD}/resistor.step" ),
                                      VECTOR2I( 10 * MM, 10 * MM ), false );
    FOOTPRINT* r2 = addPartWithModel( board, wxS( "R2" ), wxS( "${KICAD10_3DMODEL_DIR}/resistor.step" ),
                                      VECTOR2I( 20 * MM, 10 * MM ), true );
    addPartWithModel( board, wxS( "R3" ), wxS( "${KICTIUM_1184_VARIABLE}/resistor.step" ), VECTOR2I( 30 * MM, 10 * MM ),
                      false );
    FOOTPRINT* c1 = addPartWithModel( board, wxS( "C1" ), wxS( "capacitor.wrl" ), VECTOR2I( 40 * MM, 10 * MM ), true );

    r1->Models()[0].m_Offset = VECTOR3D( 1.0, 0.5, 0.3 );
    r1->Models()[0].m_Rotation = VECTOR3D( 0, 0, 90 );
    r2->Models()[0].m_Offset = VECTOR3D( 2.0, -1.0, 0.1 );
    r2->Models()[0].m_Rotation = VECTOR3D( 10, 20, 30 );
    r2->Models()[0].m_Scale = VECTOR3D( 2, 2, 2 );
    c1->Models()[0].m_Show = false;

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    const std::vector<uint8_t> bodies = streamBytes( file, "ComponentBodies6", "Data" );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "ComponentBodies6", "Header" ), 0 ), 4u );
    BOOST_CHECK_EQUAL( occurrences( bodies, "|MODEL.EMBED=TRUE|MODEL.NAME=resistor.step|" ), 3u );
    BOOST_CHECK_EQUAL( occurrences( bodies, "|MODEL.EMBED=TRUE|MODEL.NAME=capacitor.step|" ), 1u );
    BOOST_CHECK_EQUAL( occurrences( bodies, "MODEL.EMBED=FALSE" ), 0u );

    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "Models", "Header" ), 0 ), 2u );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "ModelsNoEmbed", "Header" ), 0 ), 0u );

    // One of each file's content, in either order
    std::set<std::vector<uint8_t>> listed = { streamBytes( file, "Models", "0" ), streamBytes( file, "Models", "1" ) };
    std::set<std::vector<uint8_t>> expected;

    for( const char* name : { "resistor", "capacitor" } )
    {
        const std::string content = stepContent( name );
        expected.insert( ALTIUM_WRITING::zlibCompress( content.data(), content.size() ) );
    }

    BOOST_CHECK( listed == expected );

    BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) ),
                       0u );

    // Read back: every part has its model, embedded, where it was and turned as it was
    std::unique_ptr<BOARD> back;
    roundTripBoard( board, wxS( "kictium_1184_linked" ), nullptr, &back );
    BOOST_REQUIRE( back );

    for( const FOOTPRINT* before : board.Footprints() )
    {
        BOOST_TEST_CONTEXT( before->GetReference() )
        {
            const FOOTPRINT* after = back->FindFootprintByReference( before->GetReference() );
            BOOST_REQUIRE( after );
            BOOST_REQUIRE_EQUAL( after->Models().size(), 1u );

            const FP_3DMODEL& was = before->Models()[0];
            const FP_3DMODEL& is = after->Models()[0];
            const wxString    name =
                    before->GetReference() == wxS( "C1" ) ? wxS( "capacitor.step" ) : wxS( "resistor.step" );

            BOOST_CHECK_EQUAL( is.m_Filename, wxS( "kicad-embed://" ) + name );
            BOOST_CHECK_SMALL( is.m_Offset.x - was.m_Offset.x, 0.001 );
            BOOST_CHECK_SMALL( is.m_Offset.y - was.m_Offset.y, 0.001 );
            BOOST_CHECK_SMALL( is.m_Offset.z - was.m_Offset.z, 0.001 );
            BOOST_CHECK_SMALL( std::remainder( is.m_Rotation.x - was.m_Rotation.x, 360.0 ), 0.001 );
            BOOST_CHECK_SMALL( std::remainder( is.m_Rotation.y - was.m_Rotation.y, 360.0 ), 0.001 );
            BOOST_CHECK_SMALL( std::remainder( is.m_Rotation.z - was.m_Rotation.z, 360.0 ), 0.001 );
        }
    }

    board.ClearProject();

    if( hadVariable )
        wxSetEnv( variable, previous );
    else
        wxUnsetEnv( variable );
}


/// A linked model with no STEP file is an extruded outline with no link, and the report counts each such model once,
/// not once for each footprint that uses it (#1184)
BOOST_AUTO_TEST_CASE( LinkedModelsWithNoStepFileAreCountedOnceEach )
{
    MODEL_DIRECTORY directory( wxS( "kictium_1184_missing" ) );
    const wxString  alone = directory.Add( wxS( "alone.wrl" ), "#VRML V2.0 utf8\n" );
    const wxString  missing = wxFileName( directory.m_path, wxS( "missing.step" ) ).GetFullPath();

    BOARD board;
    addPartWithModel( board, wxS( "R1" ), missing, VECTOR2I( 10 * MM, 10 * MM ), false );
    addPartWithModel( board, wxS( "R2" ), missing, VECTOR2I( 20 * MM, 10 * MM ), true );
    addPartWithModel( board, wxS( "R3" ), alone, VECTOR2I( 30 * MM, 10 * MM ), false );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    const std::vector<uint8_t> bodies = streamBytes( file, "ComponentBodies6", "Data" );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "ComponentBodies6", "Header" ), 0 ), 3u );
    BOOST_CHECK_EQUAL( occurrences( bodies, "|MODEL.MODELTYPE=0|" ), 3u );
    BOOST_CHECK_EQUAL( occurrences( bodies, "missing.step" ), 0u );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "Models", "Header" ), 0 ), 0u );

    const auto loss = writer.GetLosses().find( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) );
    BOOST_REQUIRE( loss != writer.GetLosses().end() );
    BOOST_CHECK_EQUAL( loss->second, 2 );
}


/// A filled outline of only two different points has no area to make a region of: it is the line its stroke draws,
/// and was left out without a word (#1183)
BOOST_AUTO_TEST_CASE( FilledOutlineOfTwoDifferentPointsIsATrack )
{
    BOARD      board;
    PCB_SHAPE* shape = new PCB_SHAPE( &board, SHAPE_T::POLY );
    shape->SetLayer( F_SilkS );
    shape->SetPolyPoints( { VECTOR2I( 0, 0 ), VECTOR2I( 0, 3 * MM ), VECTOR2I( 0, 3 * MM ) } );
    shape->SetFillMode( FILL_T::FILLED_SHAPE );
    shape->SetStroke( STROKE_PARAMS( 254000, LINE_STYLE::SOLID ) );
    board.Add( shape );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "Tracks6", "Header" ), 0 ), 1u );
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "Regions6", "Header" ), 0 ), 0u );
}


namespace
{

/// The ends of the strokes KiCad draws \a aText with
std::vector<VECTOR2I> drawnStrokes( const PCB_TEXT& aText )
{
    std::vector<VECTOR2I>           ends;
    std::shared_ptr<SHAPE_COMPOUND> shape = aText.GetEffectiveTextShape();

    for( SHAPE* stroke : shape->Shapes() )
    {
        const SEG segment = static_cast<SHAPE_SEGMENT*>( stroke )->GetSeg();
        ends.push_back( segment.A );
        ends.push_back( segment.B );
    }

    return ends;
}


/// How far apart two drawings are once \a aMove is taken out: the farthest any end of one is from the other's
double drawingDistance( const std::vector<VECTOR2I>& aBefore, const std::vector<VECTOR2I>& aAfter,
                        const VECTOR2I& aMove )
{
    auto farthest = []( const std::vector<VECTOR2I>& aFrom, const std::vector<VECTOR2I>& aTo, const VECTOR2I& aShift )
    {
        double worst = 0.0;

        for( const VECTOR2I& from : aFrom )
        {
            double nearest = std::numeric_limits<double>::max();

            for( const VECTOR2I& to : aTo )
            {
                const VECTOR2I apart = from + aShift - to;
                nearest = std::min( nearest, std::hypot( apart.x, apart.y ) );
            }

            worst = std::max( worst, nearest );
        }

        return worst;
    };

    return std::max( farthest( aBefore, aAfter, aMove ), farthest( aAfter, aBefore, -aMove ) );
}

} // namespace


/// KiCad draws a footprint's text that keeps upright turned half a turn about its anchor where it would read upside
/// down. The record carries the angle drawn and the place that goes with it, whether the text is mirrored, as bottom
/// side text is, or has several lines: the file read back draws as the board does (#943 did the unmirrored strings)
BOOST_AUTO_TEST_CASE( FootprintTextKeptUprightIsDrawnWhereItWas )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );
    int count = 0;

    for( bool isBack : { false, true } )
    {
        for( bool isMirrored : { false, true } )
        {
            for( int degrees : { 0, 90, 180, 270 } )
            {
                for( bool isLeftBottom : { false, true } )
                {
                    for( bool isMultiline : { false, true } )
                    {
                        const wxString reference = wxString::Format( wxS( "R%d" ), ++count );
                        const VECTOR2I position( ( count % 8 ) * 20 * MM, ( count / 8 ) * 20 * MM );

                        FOOTPRINT* footprint = new FOOTPRINT( &board );
                        footprint->SetFPID( LIB_ID( wxS( "test" ), reference ) );
                        footprint->SetPosition( position );
                        board.Add( footprint );

                        if( isBack )
                            footprint->Flip( position, FLIP_DIRECTION::LEFT_RIGHT );

                        footprint->SetOrientationDegrees( count % 3 * 90 );
                        footprint->SetReference( reference );
                        footprint->Value().SetVisible( false );

                        PCB_TEXT& text = footprint->Reference();
                        text.SetLayer( isBack ? B_SilkS : F_SilkS );
                        text.SetVisible( true );
                        text.SetText( isMultiline ? reference + wxS( "\nFg" ) : reference );
                        text.SetTextSize( VECTOR2I( MM, MM ) );
                        text.SetTextThickness( 125000 );
                        text.SetTextPos( position + VECTOR2I( 0, 3 * MM ) );
                        text.SetMirrored( isMirrored );
                        text.SetKeepUpright( true );
                        text.SetTextAngleDegrees( degrees );
                        text.SetHorizJustify( isLeftBottom ? GR_TEXT_H_ALIGN_LEFT : GR_TEXT_H_ALIGN_CENTER );
                        text.SetVertJustify( isLeftBottom ? GR_TEXT_V_ALIGN_BOTTOM : GR_TEXT_V_ALIGN_CENTER );
                    }
                }
            }
        }
    }

    std::unique_ptr<BOARD> back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_upright" ), nullptr, &back );
    BOOST_REQUIRE( back );

    for( const FOOTPRINT* before : board.Footprints() )
    {
        const FOOTPRINT* after = nullptr;

        for( const FOOTPRINT* candidate : back->Footprints() )
        {
            if( candidate->Reference().GetText() == before->Reference().GetText() )
                after = candidate;
        }

        BOOST_REQUIRE( after );

        const double apart = drawingDistance( drawnStrokes( before->Reference() ), drawnStrokes( after->Reference() ),
                                              after->GetPosition() - before->GetPosition() );

        BOOST_CHECK_MESSAGE( apart < 0.01 * MM, before->Reference().GetText()
                                                        << ( before->IsFlipped() ? " bottom" : " top" )
                                                        << ( before->Reference().IsMirrored() ? " mirrored" : "" )
                                                        << " at " << before->Reference().GetTextAngle().AsDegrees()
                                                        << " is " << apart / MM << " mm from where it was drawn" );
    }
}


/// Altium knocks out TrueType texts only, so a stroke font's knockout is named as lost (#1259)
BOOST_AUTO_TEST_CASE( StrokeTextKnockoutIsReported )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    PCB_TEXT* text = new PCB_TEXT( &board );
    text->SetLayer( F_SilkS );
    text->SetText( wxS( "KNOCKED" ) );
    text->SetIsKnockout( true );
    board.Add( text );

    std::map<wxString, int> losses;
    roundTripBoard( board, wxS( "kictium_pcbdoc_strokeknockout" ), &losses );

    BOOST_CHECK_EQUAL( losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::STROKE_TEXT_KNOCKOUT )], 1 );
}


/// A text with nothing in it loses nothing, whatever its layer, and the report says nothing of it (#1259)
BOOST_AUTO_TEST_CASE( EmptyTextIsNoLoss )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    PCB_TEXT* text = new PCB_TEXT( &board );
    text->SetLayer( Dwgs_User );
    text->SetText( wxEmptyString );
    board.Add( text );

    std::map<wxString, int> losses;
    roundTripBoard( board, wxS( "kictium_pcbdoc_emptytext" ), &losses );

    BOOST_CHECK_EQUAL( losses.count( AltiumPcbLossText( ALTIUM_PCB_LOSS::TEXT_ON_UNMAPPED_LAYER ) ), 0u );
}


/// A text box comes back a text box, where it was and justified as it was; Altium's frame has no border, so a
/// border comes back as lines beside it (#1259)
BOOST_AUTO_TEST_CASE( TextBoxesAreWrittenAsTextFrames )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );
    int count = 0;

    for( bool isMirrored : { false, true } )
    {
        for( int degrees : { 0, 90, 180, 270, 30 } )
        {
            for( GR_TEXT_H_ALIGN_T align : { GR_TEXT_H_ALIGN_LEFT, GR_TEXT_H_ALIGN_CENTER, GR_TEXT_H_ALIGN_RIGHT } )
            {
                PCB_TEXTBOX* box = new PCB_TEXTBOX( &board );
                box->SetLayer( isMirrored ? B_SilkS : F_SilkS );
                box->SetText( wxString::Format( wxS( "BOX %d" ), ++count ) );
                box->SetStart( VECTOR2I( ( count % 6 ) * 20 * MM, ( count / 6 ) * 20 * MM ) );
                box->SetEnd( box->GetStart() + VECTOR2I( 10 * MM, 4 * MM ) );
                box->SetTextSize( VECTOR2I( MM, MM ) );
                box->SetTextThickness( 125000 );
                box->SetTextAngle( EDA_ANGLE( degrees, DEGREES_T ) );
                box->SetMirrored( isMirrored );
                box->SetHorizJustify( align );
                box->SetVertJustify( GR_TEXT_V_ALIGN_TOP );
                box->SetMarginLeft( MM / 4 );
                box->SetMarginRight( MM / 4 );
                box->SetMarginTop( MM / 4 );
                box->SetMarginBottom( MM / 4 );
                box->SetBorderEnabled( false );
                board.Add( box );
            }
        }
    }

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_textbox" ), &losses, &back );
    BOOST_REQUIRE( back );
    for( const auto& [reason, number] : losses )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "text" ) ), reason << ": " << number );

    std::map<wxString, const PCB_TEXTBOX*> read;

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        if( item->Type() == PCB_TEXTBOX_T )
        {
            const PCB_TEXTBOX* box = static_cast<const PCB_TEXTBOX*>( item );
            read[box->GetText()] = box;
        }
    }

    BOOST_REQUIRE_EQUAL( read.size(), static_cast<size_t>( count ) );

    // The two boards stand apart by what the export moves the whole board
    std::optional<VECTOR2I> moved;

    for( const BOARD_ITEM* item : board.Drawings() )
    {
        const PCB_TEXTBOX* before = static_cast<const PCB_TEXTBOX*>( item );
        BOOST_REQUIRE( read.count( before->GetText() ) );
        const PCB_TEXTBOX* after = read[before->GetText()];

        BOOST_TEST_CONTEXT( before->GetText() )
        {
            if( !moved )
                moved = after->GetStart() - before->GetStart();

            BOOST_CHECK_LT( ( after->GetStart() - *moved - before->GetStart() ).EuclideanNorm(), MM / 100 );
            BOOST_CHECK_LT( ( after->GetEnd() - *moved - before->GetEnd() ).EuclideanNorm(), MM / 100 );
            BOOST_CHECK_EQUAL( after->GetTextAngle().AsDegrees(), before->GetTextAngle().AsDegrees() );
            BOOST_CHECK_EQUAL( after->IsMirrored(), before->IsMirrored() );
            BOOST_CHECK_EQUAL( after->GetHorizJustify(), before->GetHorizJustify() );
            BOOST_CHECK_EQUAL( after->GetMarginLeft(), before->GetMarginLeft() );
            BOOST_CHECK( !after->IsBorderEnabled() );
        }
    }
}


/// A text box's border is lines beside its frame, and the report says so (#1259)
BOOST_AUTO_TEST_CASE( TextBoxBorderIsWrittenAsLines )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    PCB_TEXTBOX* box = new PCB_TEXTBOX( &board );
    box->SetLayer( F_SilkS );
    box->SetText( wxS( "BOXED" ) );
    box->SetStart( VECTOR2I( 0, 0 ) );
    box->SetEnd( VECTOR2I( 10 * MM, 4 * MM ) );
    box->SetTextSize( VECTOR2I( MM, MM ) );
    box->SetTextThickness( 125000 );
    box->SetBorderEnabled( true );
    box->SetBorderWidth( MM / 10 );
    board.Add( box );

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_textborder" ), &losses, &back );
    BOOST_REQUIRE( back );

    int boxes = 0;
    int lines = 0;

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        boxes += item->Type() == PCB_TEXTBOX_T ? 1 : 0;
        lines += item->Type() == PCB_SHAPE_T && item->GetLayer() == F_SilkS ? 1 : 0;
    }

    BOOST_CHECK_EQUAL( boxes, 1 );
    BOOST_CHECK_EQUAL( lines, 4 );
    BOOST_CHECK_EQUAL( losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::TEXTBOX_BORDER_AS_LINES )], 1 );
}


/// A footprint's extruded 3D bodies are Altium's own extruded bodies: their outline, heights and color come back
/// (#1259)
BOOST_AUTO_TEST_CASE( ExtrudedBodiesAreWritten )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    for( bool isBack : { false, true } )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( wxS( "test" ), isBack ? wxS( "back" ) : wxS( "front" ) ) );
        footprint->SetReference( isBack ? wxS( "U2" ) : wxS( "U1" ) );
        const VECTOR2I position( isBack ? 30 * MM : 10 * MM, 10 * MM );
        footprint->SetPosition( position );
        board.Add( footprint );

        if( isBack )
            footprint->Flip( position, FLIP_DIRECTION::LEFT_RIGHT );

        footprint->SetOrientationDegrees( 30 );

        PCB_3D_BODY* body = new PCB_3D_BODY( footprint );
        footprint->Add( body, ADD_MODE::APPEND );

        SHAPE_POLY_SET outline;
        outline.NewOutline();
        outline.Append( position.x - MM, position.y - MM );
        outline.Append( position.x + 2 * MM, position.y - MM );
        outline.Append( position.x + 2 * MM, position.y + MM );
        outline.Append( position.x - MM, position.y + MM );
        body->SetBoardOutline( outline );

        EXTRUDED_3D_BODY& extruded = *body->MutableExtruded();
        extruded.m_height = 2 * MM;
        extruded.m_standoff = MM / 4;
        extruded.m_color = KIGFX::COLOR4D( 0.2, 0.4, 0.6, 0.8 );
    }

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_bodies" ), &losses, &back );
    BOOST_REQUIRE( back );

    for( const auto& [reason, number] : losses )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "3D" ) ) && !reason.Contains( wxS( "graphic item" ) ),
                             reason << ": " << number );

    for( const FOOTPRINT* before : board.Footprints() )
    {
        const FOOTPRINT* after = nullptr;

        for( const FOOTPRINT* candidate : back->Footprints() )
        {
            if( candidate->GetReference() == before->GetReference() )
                after = candidate;
        }

        BOOST_REQUIRE( after );
        BOOST_TEST_CONTEXT( before->GetReference() )
        {
            BOOST_REQUIRE_EQUAL( after->Bodies().size(), 1u );

            const EXTRUDED_3D_BODY& was = *before->Bodies().front()->GetExtruded();
            const EXTRUDED_3D_BODY& is = *after->Bodies().front()->GetExtruded();

            BOOST_CHECK_LE( std::abs( is.m_height - was.m_height ), 10 );
            BOOST_CHECK_LE( std::abs( is.m_standoff - was.m_standoff ), 10 );
            BOOST_CHECK_CLOSE( is.m_color.r, was.m_color.r, 1.0 );
            BOOST_CHECK_CLOSE( is.m_color.g, was.m_color.g, 1.0 );
            BOOST_CHECK_CLOSE( is.m_color.b, was.m_color.b, 1.0 );
            BOOST_CHECK_CLOSE( is.m_color.a, was.m_color.a, 1.0 );

            BOX2I wasBox = before->Bodies().front()->GetBoardOutline().BBox();
            BOX2I isBox = after->Bodies().front()->GetBoardOutline().BBox();
            wasBox.Move( after->GetPosition() - before->GetPosition() );
            BOOST_CHECK_LT( ( isBox.GetOrigin() - wasBox.GetOrigin() ).EuclideanNorm(), MM / 100 );
            BOOST_CHECK_LT( ( isBox.GetEnd() - wasBox.GetEnd() ).EuclideanNorm(), MM / 100 );
        }
    }
}


/// A ring-shaped extruded body, held as Altium holds it (one outline, out to the hole and back along a slit), keeps
/// its hole (#1259)
BOOST_AUTO_TEST_CASE( ExtrudedBodyHoleIsKept )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    FOOTPRINT* footprint = new FOOTPRINT( &board );
    footprint->SetFPID( LIB_ID( wxS( "test" ), wxS( "ring" ) ) );
    footprint->SetReference( wxS( "U1" ) );
    footprint->SetPosition( VECTOR2I( 10 * MM, 10 * MM ) );
    board.Add( footprint );

    PCB_3D_BODY* body = new PCB_3D_BODY( footprint );
    footprint->Add( body, ADD_MODE::APPEND );

    SHAPE_POLY_SET outline;
    outline.NewOutline();

    // Around the 4 mm square, then in along the slit and around the 2 mm square the other way
    for( const VECTOR2I& corner :
         { VECTOR2I( -2, -2 ), VECTOR2I( 2, -2 ), VECTOR2I( 2, 2 ), VECTOR2I( -2, 2 ), VECTOR2I( -2, -2 ),
           VECTOR2I( -1, -1 ), VECTOR2I( -1, 1 ), VECTOR2I( 1, 1 ), VECTOR2I( 1, -1 ), VECTOR2I( -1, -1 ) } )
    {
        outline.Append( footprint->GetPosition() + corner * MM );
    }

    body->SetBoardOutline( outline );
    body->MutableExtruded()->m_height = MM;

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_body_hole" ), &losses, &back );
    BOOST_REQUIRE( back );

    for( const auto& [reason, number] : losses )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "3D" ) ), reason << ": " << number );

    BOOST_REQUIRE_EQUAL( back->Footprints().size(), 1u );
    BOOST_REQUIRE_EQUAL( back->Footprints().front()->Bodies().size(), 1u );

    SHAPE_POLY_SET ring = back->Footprints().front()->Bodies().front()->GetBoardOutline();
    ring.Simplify();
    BOOST_CHECK_CLOSE( ring.Area(), 12.0 * MM * MM, 0.01 );
}


/// A bold text keeps the width it holds and stays where it was: Altium's stroke width is the width before it is
/// clamped to the text's size (#1259)
BOOST_AUTO_TEST_CASE( BoldTextKeepsItsPenWidth )
{
    struct CASE
    {
        const wxChar* content;
        int           width;
        int           height;
        int           thickness;
        bool          isMirrored;
    };

    // The first is wide enough for its bold pen, the others are clamped
    for( const CASE& c :
         { CASE{ wxS( "BOLD" ), MM, MM, MM / 10, false }, CASE{ wxS( "1" ), 532525, 700000, 93750, false },
           CASE{ wxS( "4" ), 698493, 700000, 93750, true }, CASE{ wxS( "T" ), 699753, 600000, 93750, false } } )
    {
        BOARD board;
        board.SetCopperLayerCount( 2 );

        // A line whose start says by how much the export moved the board
        PCB_SHAPE* marker = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
        marker->SetLayer( F_SilkS );
        marker->SetStart( VECTOR2I( 0, 0 ) );
        marker->SetEnd( VECTOR2I( MM, 0 ) );
        marker->SetWidth( MM / 10 );
        board.Add( marker );

        PCB_TEXT* text = new PCB_TEXT( &board );
        text->SetLayer( F_SilkS );
        text->SetText( c.content );
        text->SetTextSize( VECTOR2I( c.width, c.height ) );
        text->SetTextThickness( c.thickness );
        text->SetBoldFlag( true );
        text->SetMirrored( c.isMirrored );
        text->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        text->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        text->SetTextPos( VECTOR2I( 10 * MM, 10 * MM ) );
        board.Add( text );

        std::unique_ptr<BOARD> back;
        roundTripBoard( board, wxS( "kictium_pcbdoc_bold" ), nullptr, &back );
        BOOST_REQUIRE( back );

        VECTOR2I        moved;
        const PCB_TEXT* read = nullptr;

        for( const BOARD_ITEM* item : back->Drawings() )
        {
            const PCB_SHAPE* shape = dynamic_cast<const PCB_SHAPE*>( item );

            if( shape && shape->GetLayer() == F_SilkS )
                moved = shape->GetStart();
            else if( !read )
                read = dynamic_cast<const PCB_TEXT*>( item );
        }

        BOOST_REQUIRE( read );
        BOOST_TEST_CONTEXT( wxString( c.content ) )
        {
            BOOST_CHECK( read->IsBold() );
            BOOST_CHECK_LE( std::abs( read->GetTextThickness() - c.thickness ), 20 );
            BOOST_CHECK_LE( std::abs( read->GetTextWidth() - c.width ), c.width / 100 );
            BOOST_CHECK_LT( ( read->GetTextPos() - moved - text->GetTextPos() ).EuclideanNorm(), MM / 100 );
        }
    }
}


/// A string whose glyphs are no wider than their pen is drawn where it was, and a lone point is no special string
/// (#1259)
BOOST_AUTO_TEST_CASE( ThinTextsStayInPlace )
{
    for( const wxString& content : { wxString( wxS( "I" ) ), wxString( wxS( "." ) ), wxString( wxS( "|" ) ) } )
    {
        for( bool isMirrored : { false, true } )
        {
            for( int degrees : { 0, 90 } )
            {
                BOARD board;
                board.SetCopperLayerCount( 2 );

                // A line whose start says by how much the export moved the board
                PCB_SHAPE* marker = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
                marker->SetLayer( F_SilkS );
                marker->SetStart( VECTOR2I( 0, 0 ) );
                marker->SetEnd( VECTOR2I( MM, 0 ) );
                marker->SetWidth( MM / 10 );
                board.Add( marker );

                PCB_TEXT* text = new PCB_TEXT( &board );
                text->SetLayer( F_SilkS );
                text->SetText( content );
                text->SetTextSize( VECTOR2I( MM * 6 / 5, MM * 6 / 5 ) );
                text->SetTextThickness( MM / 5 );
                text->SetTextAngle( EDA_ANGLE( degrees, DEGREES_T ) );
                text->SetMirrored( isMirrored );
                text->SetTextPos( VECTOR2I( 10 * MM, 10 * MM ) );
                board.Add( text );

                std::unique_ptr<BOARD> back;
                roundTripBoard( board, wxS( "kictium_pcbdoc_thin" ), nullptr, &back );
                BOOST_REQUIRE( back );

                VECTOR2I        moved;
                const PCB_TEXT* read = nullptr;

                for( const BOARD_ITEM* item : back->Drawings() )
                {
                    const PCB_SHAPE* shape = dynamic_cast<const PCB_SHAPE*>( item );

                    if( shape && shape->GetLayer() == F_SilkS )
                        moved = shape->GetStart();
                    else if( !read )
                        read = dynamic_cast<const PCB_TEXT*>( item );
                }

                BOOST_REQUIRE( read );
                BOOST_TEST_CONTEXT( content << ( isMirrored ? " mirrored " : " " ) << degrees )
                {
                    BOOST_CHECK_EQUAL( read->GetText(), content );

                    const BOX2I was = text->GetEffectiveTextShape()->BBox();
                    BOX2I       is = read->GetEffectiveTextShape()->BBox();
                    is.Move( -moved );
                    BOOST_CHECK_LT( ( is.GetOrigin() - was.GetOrigin() ).EuclideanNorm(), MM / 50 );
                }
            }
        }
    }
}


/// A frame of Altium's holds a negative margin, its text standing outside its edges (#1379)
BOOST_AUTO_TEST_CASE( TextBoxNegativeMarginsAreKept )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    PCB_TEXTBOX* box = new PCB_TEXTBOX( &board );
    box->SetLayer( F_SilkS );
    box->SetText( wxS( "BOX" ) );
    box->SetTextSize( VECTOR2I( MM, MM ) );
    box->SetStart( VECTOR2I( 10 * MM, 10 * MM ) );
    box->SetEnd( VECTOR2I( 20 * MM, 13 * MM ) );
    box->SetBorderEnabled( false );
    box->SetMarginLeft( -MM / 5 );
    box->SetMarginTop( -MM / 5 );
    box->SetMarginRight( -MM / 5 );
    box->SetMarginBottom( -MM / 5 );
    board.Add( box );

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_negative_margins" ), &losses, &back );
    BOOST_REQUIRE( back );

    for( const auto& [reason, number] : losses )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "text" ) ), reason << ": " << number );

    const PCB_TEXTBOX* read = nullptr;

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        if( item->Type() == PCB_TEXTBOX_T )
            read = static_cast<const PCB_TEXTBOX*>( item );
    }

    BOOST_REQUIRE( read );

    // An Altium unit is 2.54 nm
    for( int margin : { read->GetMarginLeft(), read->GetMarginTop(), read->GetMarginRight(), read->GetMarginBottom() } )
        BOOST_CHECK_LE( std::abs( margin + MM / 5 ), 3 );
}


/// A text variable is written as Altium's special string, so that Altium substitutes it too, and it keeps its
/// width when the board defines it as nothing, as an import does for Altium's .Legend (#1259)
BOOST_AUTO_TEST_CASE( TextVariablesAreSpecialStrings )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );
    board.SetProperties( { { wxS( "LEGEND" ), wxEmptyString } } );

    for( const wxString& content : { wxString( wxS( "${LEGEND}" ) ), wxString( wxS( "REV ${REVISION} ${LAYER}" ) ) } )
    {
        PCB_TEXT* text = new PCB_TEXT( &board );
        text->SetLayer( Dwgs_User );
        text->SetText( content );
        text->SetTextSize( VECTOR2I( 1733718, 1524000 ) );
        text->SetTextThickness( 254000 );
        text->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        text->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        text->SetTextPos( VECTOR2I( 10 * MM, 10 * MM ) );
        board.Add( text );
    }

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_variables" ), &losses, &back );
    BOOST_REQUIRE( back );

    // .LEGEND and .Layer_Name are Altium's own; .REVISION only a parameter of its project would fill in
    BOOST_CHECK_EQUAL( losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::TEXT_VARIABLE_NEEDS_PARAMETER )], 1 );
    BOOST_CHECK_EQUAL( losses.count( AltiumPcbLossText( ALTIUM_PCB_LOSS::TEXT_VARIABLE_NOT_SUBSTITUTED ) ), 0u );

    std::set<wxString> texts;

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        if( const PCB_TEXT* read = dynamic_cast<const PCB_TEXT*>( item ) )
        {
            texts.insert( read->GetText() );

            if( read->GetText() == wxS( "${LEGEND}" ) )
                BOOST_CHECK_CLOSE( static_cast<double>( read->GetTextWidth() ), 1733718.0, 1.0 );
        }
    }

    BOOST_CHECK_EQUAL( texts.count( wxS( "${LEGEND}" ) ), 1u );
    // Read without a project, .REVISION is no name Altium has of its own, and stays as written (#1322)
    BOOST_CHECK_EQUAL( texts.count( wxS( "REV '.REVISION' ${LAYER}" ) ), 1u );

    // Altium's spelling of them, which only a read of the file's strings can tell
    BOOST_CHECK_EQUAL( AltiumPcbKiCadStringsToSpecialStrings( wxS( "${LEGEND}" ) ), wxString( wxS( ".LEGEND" ) ) );
    BOOST_CHECK_EQUAL( AltiumPcbKiCadStringsToSpecialStrings( wxS( "REV ${REVISION} ${LAYER}" ) ),
                       wxString( wxS( "REV '.REVISION' '.Layer_Name'" ) ) );
    BOOST_CHECK_EQUAL( AltiumPcbKiCadStringsToSpecialStrings( wxS( "${U1:VALUE} ${Rev}" ) ),
                       wxString( wxS( "${U1:VALUE} ${Rev}" ) ) );
}


/// A real hole in a body's own outline, which Altium's single ring holds by a slit (#1259)
BOOST_AUTO_TEST_CASE( ExtrudedBodyOwnHoleIsKept )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    FOOTPRINT* footprint = new FOOTPRINT( &board );
    footprint->SetFPID( LIB_ID( wxS( "test" ), wxS( "holed" ) ) );
    footprint->SetReference( wxS( "U1" ) );
    footprint->SetPosition( VECTOR2I( 10 * MM, 10 * MM ) );
    board.Add( footprint );

    PCB_3D_BODY* body = new PCB_3D_BODY( footprint );
    footprint->Add( body, ADD_MODE::APPEND );

    // Set as held, in the footprint's frame
    SHAPE_POLY_SET& outline = body->MutableExtruded()->m_outline;
    auto            square = [&]( int aHalf, int aHole )
    {
        for( const VECTOR2I& corner : { VECTOR2I( -1, -1 ), VECTOR2I( 1, -1 ), VECTOR2I( 1, 1 ), VECTOR2I( -1, 1 ) } )
            outline.Append( corner * aHalf, -1, aHole );
    };

    outline.NewOutline();
    square( 2 * MM, -1 );
    outline.NewHole();
    square( MM, 0 );
    body->MutableExtruded()->m_height = MM;

    std::unique_ptr<BOARD> back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_body_own_hole" ), nullptr, &back );
    BOOST_REQUIRE( back );
    BOOST_REQUIRE_EQUAL( back->Footprints().size(), 1u );
    BOOST_REQUIRE_EQUAL( back->Footprints().front()->Bodies().size(), 1u );

    SHAPE_POLY_SET ring = back->Footprints().front()->Bodies().front()->GetBoardOutline();
    ring.Simplify();
    BOOST_CHECK_CLOSE( ring.Area(), 12.0 * MM * MM, 0.01 );
}


/// A TrueType text stays in its font, drawn where it was, and one knocked out stays knocked out (#1259)
BOOST_AUTO_TEST_CASE( TrueTypeAndKnockoutTextsAreKept )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );
    int count = 0;

    // A line whose end says by how much the export moved the board
    PCB_SHAPE* marker = new PCB_SHAPE( &board, SHAPE_T::SEGMENT );
    marker->SetLayer( F_SilkS );
    marker->SetStart( VECTOR2I( 0, 0 ) );
    marker->SetEnd( VECTOR2I( MM, 0 ) );
    marker->SetWidth( MM / 10 );
    board.Add( marker );

    for( const wxString& face :
         { wxString( wxS( "Arial" ) ), wxString( wxS( "Liberation Serif" ) ), wxString( wxS( "Liberation Sans" ) ) } )
    {
        for( bool isMirrored : { false, true } )
        {
            for( int degrees : { 0, 90, 30 } )
            {
                for( GR_TEXT_H_ALIGN_T align : { GR_TEXT_H_ALIGN_LEFT, GR_TEXT_H_ALIGN_CENTER } )
                {
                    PCB_TEXT* text = new PCB_TEXT( &board );
                    text->SetLayer( isMirrored ? B_SilkS : F_SilkS );
                    text->SetText( wxString::Format( wxS( "Text %d" ), ++count ) );
                    text->SetTextPos( VECTOR2I( ( count % 6 ) * 20 * MM, ( count / 6 + 1 ) * 10 * MM ) );
                    text->SetTextSize( VECTOR2I( 2 * MM, 2 * MM ) );
                    text->SetTextThickness( 250000 );
                    text->SetTextAngle( EDA_ANGLE( degrees, DEGREES_T ) );
                    text->SetMirrored( isMirrored );
                    text->SetHorizJustify( align );
                    text->SetVertJustify( GR_TEXT_V_ALIGN_CENTER );

                    text->SetFont( KIFONT::FONT::GetFont( face ) );
                    text->SetIsKnockout( face == wxS( "Liberation Sans" ) );

                    board.Add( text );
                }
            }
        }
    }

    std::unique_ptr<BOARD> back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_truetype" ), nullptr, &back );
    BOOST_REQUIRE( back );

    std::map<wxString, const PCB_TEXT*> read;
    std::optional<VECTOR2I>             moved;

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        if( item->Type() == PCB_TEXT_T )
            read[static_cast<const PCB_TEXT*>( item )->GetText()] = static_cast<const PCB_TEXT*>( item );
        else if( item->Type() == PCB_SHAPE_T && item->GetLayer() == F_SilkS )
            moved = static_cast<const PCB_SHAPE*>( item )->GetStart() - marker->GetStart();
    }

    BOOST_REQUIRE( moved );
    BOOST_REQUIRE_EQUAL( read.size(), static_cast<size_t>( count ) );

    for( const BOARD_ITEM* item : board.Drawings() )
    {
        if( item->Type() != PCB_TEXT_T )
            continue;

        const PCB_TEXT* before = static_cast<const PCB_TEXT*>( item );
        const PCB_TEXT* after = read[before->GetText()];
        BOOST_REQUIRE( after );

        BOOST_TEST_CONTEXT( before->GetText() )
        {
            BOOST_CHECK_EQUAL( after->IsKnockout(), before->IsKnockout() );
            BOOST_CHECK_EQUAL( after->GetFontName(), before->GetFontName() );

            BOX2I was = before->GetEffectiveTextShape()->BBox();
            BOX2I is = after->GetEffectiveTextShape()->BBox();
            was.Move( *moved );
            BOOST_CHECK_LT( ( is.GetOrigin() - was.GetOrigin() ).EuclideanNorm(), MM / 10 );
            BOOST_CHECK_LT( ( is.GetEnd() - was.GetEnd() ).EuclideanNorm(), MM / 10 );
        }
    }
}


/// Altium's height of a TrueType text is the font's whole cell of Windows' metrics, so it comes from them (#1393): the
/// house fonts have cells of 1.195 and 1.458 em, and a text's em is 1.4 times its size
BOOST_AUTO_TEST_CASE( TrueTypeHeightsComeFromTheFontsCell )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );
    const std::vector<std::pair<wxString, double>> cells = { { wxS( "Monaspace Xenon" ), 1.195 },
                                                             { wxS( "Noto Serif" ), 1.458 } };
    int                                            count = 0;

    for( const auto& [face, cell] : cells )
    {
        PCB_TEXT* text = new PCB_TEXT( &board );
        text->SetLayer( F_SilkS );
        text->SetText( face );
        text->SetTextPos( VECTOR2I( 0, ++count * 10 * MM ) );
        text->SetTextSize( VECTOR2I( 2 * MM, 2 * MM ) );
        text->SetFont( KIFONT::FONT::GetFont( face ) );
        board.Add( text );
    }

    ALTIUM_PCBDOC_WRITER         writer;
    const std::vector<uint8_t>   bytes = writer.Serialize( board );
    ALTIUM_PCB_COMPOUND_FILE     file( bytes.data(), bytes.size() );
    std::map<uint32_t, wxString> noStrings;
    std::map<wxString, double>   heights;

    const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "Texts6", "Data" } );
    BOOST_REQUIRE( entry );
    ALTIUM_BINARY_PARSER reader( file, entry );

    while( reader.GetRemainingBytes() >= 4 )
    {
        ATEXT6 text( reader, noStrings );
        heights[text.fontname] = text.height;
    }

    for( const auto& [face, cell] : cells )
    {
        BOOST_TEST_CONTEXT( face )
        {
            // in the parser's nanometers, to Altium's own unit of 2.54 nm
            BOOST_CHECK_SMALL( heights[face] - 2.0 * MM * 1.4 * cell, 5.0 );
        }
    }

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_cells" ), &losses, &back );
    BOOST_REQUIRE( back );

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        if( item->Type() == PCB_TEXT_T )
            BOOST_CHECK_EQUAL( static_cast<const PCB_TEXT*>( item )->GetTextSize().y, 2 * MM );
    }

    for( const auto& [reason, lost] : losses )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "not installed" ) ), reason );
}


/// A font which is not here has no metrics to size its text by, which the report says (#1393)
BOOST_AUTO_TEST_CASE( SizeOfATextInAMissingFontIsReported )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    PCB_TEXT* text = new PCB_TEXT( &board );
    text->SetLayer( F_SilkS );
    text->SetText( wxS( "MISSING" ) );
    text->SetTextSize( VECTOR2I( 2 * MM, 2 * MM ) );
    text->SetFont( KIFONT::FONT::GetFont( wxS( "No Such Font Anywhere" ) ) );
    board.Add( text );

    std::map<wxString, int> losses;
    roundTripBoard( board, wxS( "kictium_pcbdoc_nofont" ), &losses );

    int reported = 0;

    for( const auto& [reason, lost] : losses )
    {
        if( reason.Contains( wxS( "not installed" ) ) )
            reported += lost;
    }

    BOOST_CHECK_EQUAL( reported, 1 );
}


namespace
{

/// The records of Polygons6 as written, each a length and then its properties
std::vector<std::map<std::string, std::string>> polygonRecords( BOARD& aBoard )
{
    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( aBoard );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "Polygons6", "Data" );

    std::vector<std::map<std::string, std::string>> records;

    for( size_t at = 0; at + 4 <= data.size(); )
    {
        const uint32_t length = u32At( data, at ) & 0x00FFFFFF;
        records.push_back( propertiesAt( data, at + 4, length ) );
        at += 4 + length;
    }

    BOOST_CHECK_EQUAL( records.size(), u32At( streamBytes( file, "Polygons6", "Header" ), 0 ) );
    return records;
}


ZONE* addPourZone( BOARD& aBoard, const wxString& aName, NETINFO_ITEM* aNet, const SHAPE_LINE_CHAIN& aOutline )
{
    ZONE* zone = new ZONE( &aBoard );
    zone->SetLayerSet( LSET( { F_Cu } ) );
    zone->SetZoneName( aName );

    if( aNet )
        zone->SetNet( aNet );

    zone->Outline()->AddOutline( aOutline );
    aBoard.Add( zone );
    return zone;
}


SHAPE_LINE_CHAIN rectangleChain( int aLeft, int aTop, int aWidth, int aHeight )
{
    SHAPE_LINE_CHAIN chain;
    chain.Append( aLeft, aTop );
    chain.Append( aLeft + aWidth, aTop );
    chain.Append( aLeft + aWidth, aTop + aHeight );
    chain.Append( aLeft, aTop + aHeight );
    chain.SetClosed( true );
    return chain;
}

} // namespace


/// A polygon of no net has no NET field, as Altium writes it: with NET=65535 Altium does not open the board
BOOST_AUTO_TEST_CASE( PolygonOfNoNetHasNoNetField )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );
    NETINFO_ITEM* unconnected = addNet( *board, wxS( "unconnected-(J1-PadSHLD)" ) );

    addPourZone( *board, wxS( "grounded" ), gnd, rectangleChain( 0, 0, 5 * MM, 5 * MM ) );
    addPourZone( *board, wxS( "netless" ), nullptr, rectangleChain( 10 * MM, 0, 6 * MM, 5 * MM ) );
    addPourZone( *board, wxS( "unnamed pin" ), unconnected, rectangleChain( 20 * MM, 0, 7 * MM, 5 * MM ) );

    const auto records = polygonRecords( *board );
    BOOST_REQUIRE_EQUAL( records.size(), 3u );

    for( const auto& record : records )
    {
        BOOST_TEST_CONTEXT( record.at( "NAME" ) )
        {
            if( record.at( "NAME" ) == "grounded" )
                BOOST_CHECK_EQUAL( record.count( "NET" ) ? record.at( "NET" ) : "absent", "0" );
            else
                BOOST_CHECK_EQUAL( record.count( "NET" ) ? record.at( "NET" ) : "absent", "absent" );
        }
    }

    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_polygonnets" ), nullptr, &back );

    std::multiset<std::string> nets;

    for( const ZONE* zone : back->Zones() )
    {
        if( !zone->GetIsRuleArea() )
            nets.insert( zone->GetNetname().ToStdString() );
    }

    BOOST_CHECK( nets == std::multiset<std::string>( { "", "", "GND" } ) );
}


namespace
{

/// The corners of an outline from its own lower left, without a last point that repeats the first
std::vector<VECTOR2I> corners( const SHAPE_LINE_CHAIN& aChain )
{
    std::vector<VECTOR2I> points = aChain.CPoints();

    if( points.size() > 1 && ( points.front() - points.back() ).EuclideanNorm() <= LENGTH_TOLERANCE )
        points.pop_back();

    for( VECTOR2I& point : points )
        point -= aChain.BBox().GetPosition();

    return points;
}

} // namespace


/// Altium takes the last vertex of a polygon as the closing one, so it repeats the first: without it Altium puts the
/// first corner in place of the last one, and a rectangle is saved as a triangle
BOOST_AUTO_TEST_CASE( PolygonOutlineEndsOnItsFirstCorner )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );

    addPourZone( *board, wxS( "rectangle" ), gnd, rectangleChain( 0, 0, 5 * MM, 5 * MM ) );

    // An arc between two straight edges, and an arc that is the last edge
    SHAPE_LINE_CHAIN middle;
    middle.Append( 10 * MM, 0 );
    middle.Append( 16 * MM, 0 );
    middle.Append( SHAPE_ARC( VECTOR2I( 16 * MM, 0 ), VECTOR2I( 18 * MM, 2 * MM ), VECTOR2I( 16 * MM, 4 * MM ), 0 ) );
    middle.Append( 10 * MM, 4 * MM );
    middle.SetClosed( true );
    addPourZone( *board, wxS( "arc in the middle" ), gnd, middle );

    SHAPE_LINE_CHAIN last;
    last.Append( 20 * MM, 0 );
    last.Append( 27 * MM, 0 );
    last.Append( 27 * MM, 6 * MM );
    last.Append( SHAPE_ARC( VECTOR2I( 27 * MM, 6 * MM ), VECTOR2I( 22 * MM, 5 * MM ), VECTOR2I( 20 * MM, 0 ), 0 ) );
    last.SetClosed( true );
    addPourZone( *board, wxS( "arc last" ), gnd, last );

    // An outline that already ends on its first point is not given a second one
    SHAPE_LINE_CHAIN repeated = rectangleChain( 30 * MM, 0, 8 * MM, 5 * MM );
    repeated.Append( VECTOR2I( 30 * MM, 0 ), true );
    BOOST_REQUIRE_EQUAL( repeated.PointCount(), 5 );
    addPourZone( *board, wxS( "repeated" ), gnd, repeated );

    ZONE* two = addPourZone( *board, wxS( "two outlines" ), gnd, rectangleChain( 0, 10 * MM, 9 * MM, 5 * MM ) );
    two->Outline()->AddOutline( rectangleChain( 20 * MM, 10 * MM, 10 * MM, 5 * MM ) );

    const auto records = polygonRecords( *board );
    BOOST_REQUIRE_EQUAL( records.size(), 6u );

    for( const auto& record : records )
    {
        BOOST_TEST_CONTEXT( record.at( "NAME" ) )
        {
            int closing = 0;

            while( record.count( "VX" + std::to_string( closing + 1 ) ) )
                closing++;

            auto vertex = [&]( int aIndex )
            {
                const std::string index = std::to_string( aIndex );
                return record.at( "VX" + index ) + "," + record.at( "VY" + index );
            };

            BOOST_CHECK_EQUAL( vertex( closing ), vertex( 0 ) );
            BOOST_CHECK_NE( vertex( closing - 1 ), vertex( 0 ) );
            BOOST_CHECK_EQUAL( record.at( "KIND" + std::to_string( closing ) ), "0" );
            BOOST_CHECK_EQUAL( record.count( "POINTCOUNT" ), 0u );

            if( record.at( "NAME" ) == "rectangle" || record.at( "NAME" ) == "repeated"
                || record.at( "NAME" ) == "two outlines" )
            {
                BOOST_CHECK_EQUAL( closing, 4 );
            }
        }
    }

    // Read back, every outline has the corners it had, none of them twice
    std::unique_ptr<BOARD> back;
    roundTripBoard( *board, wxS( "kictium_pcbdoc_polygonoutlines" ), nullptr, &back );

    std::vector<SHAPE_LINE_CHAIN> originals;

    for( const ZONE* zone : board->Zones() )
    {
        for( int i = 0; i < zone->Outline()->OutlineCount(); i++ )
            originals.push_back( zone->Outline()->COutline( i ) );
    }

    int matched = 0;

    for( const ZONE* zone : back->Zones() )
    {
        if( zone->GetIsRuleArea() )
            continue;

        const SHAPE_LINE_CHAIN& read = zone->Outline()->COutline( 0 );

        for( const SHAPE_LINE_CHAIN& original : originals )
        {
            // The outlines are told apart by their widths
            if( std::abs( original.BBox().GetWidth() - read.BBox().GetWidth() ) > LENGTH_TOLERANCE )
                continue;

            BOOST_TEST_CONTEXT( "outline " << original.BBox().GetWidth() )
            {
                const std::vector<VECTOR2I> expected = corners( original );
                const std::vector<VECTOR2I> actual = corners( read );
                BOOST_CHECK_EQUAL( read.PointCount(), static_cast<int>( actual.size() ) );
                BOOST_CHECK_EQUAL( read.ArcCount(), original.ArcCount() );

                // An arc is read back as a new one, whose chords need not end where the old one's did
                if( original.ArcCount() == 0 )
                    BOOST_CHECK_EQUAL( actual.size(), expected.size() );

                for( const VECTOR2I& corner : expected )
                {
                    if( original.ArcCount() > 0 )
                        break;

                    BOOST_CHECK( std::any_of( actual.begin(), actual.end(),
                                              [&]( const VECTOR2I& aRead )
                                              {
                                                  return ( aRead - corner ).EuclideanNorm() <= LENGTH_TOLERANCE;
                                              } ) );
                }

                for( size_t i = 0; i < actual.size(); i++ )
                    BOOST_CHECK_GT( ( actual[i] - actual[( i + 1 ) % actual.size()] ).EuclideanNorm(),
                                    LENGTH_TOLERANCE );

                matched++;
            }
        }
    }

    BOOST_CHECK_EQUAL( matched, 6 );
}


/// A KiCad zone covers the tracks of its own net: Altium's "pour over all same net objects", as it writes it
BOOST_AUTO_TEST_CASE( PolygonPoursOverItsOwnNet )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );

    addPourZone( *board, wxS( "solid" ), gnd, rectangleChain( 0, 0, 5 * MM, 5 * MM ) );
    ZONE* hatched = addPourZone( *board, wxS( "hatched" ), gnd, rectangleChain( 10 * MM, 0, 6 * MM, 5 * MM ) );
    hatched->SetFillMode( ZONE_FILL_MODE::HATCH_PATTERN );
    hatched->SetHatchThickness( 300000 );
    hatched->SetHatchGap( 700000 );

    const auto records = polygonRecords( *board );
    BOOST_REQUIRE_EQUAL( records.size(), 2u );

    for( const auto& record : records )
    {
        BOOST_TEST_CONTEXT( record.at( "NAME" ) )
        {
            BOOST_CHECK_EQUAL( record.at( "POUROVER" ), "TRUE" );
            BOOST_CHECK_EQUAL( record.count( "POUROVERSTYLE" ) ? record.at( "POUROVERSTYLE" ) : "absent", "1" );
        }
    }
}


/// Copper of no net is all dead to Altium, so removing dead copper would take the whole pour away. KiCad's filler
/// keeps the fill of a zone whose every outline is an island, whatever the zone's island removal mode says
BOOST_AUTO_TEST_CASE( PolygonOfNoNetKeepsItsDeadCopper )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );
    addRectangleOutline( *board );
    NETINFO_ITEM* gnd = addNet( *board, wxS( "GND" ) );

    ZONE* netless = addPourZone( *board, wxS( "netless" ), nullptr, rectangleChain( 0, 0, 5 * MM, 5 * MM ) );
    ZONE* always = addPourZone( *board, wxS( "always" ), gnd, rectangleChain( 10 * MM, 0, 5 * MM, 5 * MM ) );
    ZONE* never = addPourZone( *board, wxS( "never" ), gnd, rectangleChain( 20 * MM, 0, 5 * MM, 5 * MM ) );

    netless->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::ALWAYS );
    always->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::ALWAYS );
    never->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );

    KI_TEST::FillZones( board.get() );
    BOOST_REQUIRE_EQUAL( netless->GetFilledPolysList( F_Cu )->OutlineCount(), 1 );

    const auto records = polygonRecords( *board );
    BOOST_REQUIRE_EQUAL( records.size(), 3u );

    for( const auto& record : records )
    {
        BOOST_TEST_CONTEXT( record.at( "NAME" ) )
        {
            BOOST_CHECK_EQUAL( record.at( "REMOVEDEAD" ), record.at( "NAME" ) == "always" ? "TRUE" : "FALSE" );
        }
    }
}


/// A component says its designator or comment is shown only where that text is written: told it is, and finding none,
/// Altium makes one of its own, "Designator" or "Comment", on the overlay (#1259)
BOOST_AUTO_TEST_CASE( ComponentShowsOnlyTheTextsWritten )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    struct CASE
    {
        const wxChar* reference;
        const wxChar* value;
        PCB_LAYER_ID  valueLayer;
        bool          isValueVisible;
        const char*   nameOn;
        const char*   commentOn;
    };

    // The last value is on a User layer past Altium's mechanical ones, which has no counterpart
    const CASE cases[] = { { wxS( "U1" ), wxS( "10k" ), F_Fab, true, "TRUE", "TRUE" },
                           { wxS( "U2" ), wxS( "" ), F_Fab, true, "TRUE", "FALSE" },
                           { wxS( "" ), wxS( "10k" ), F_Fab, true, "FALSE", "TRUE" },
                           { wxS( "U4" ), wxS( "10k" ), F_Fab, false, "TRUE", "FALSE" },
                           { wxS( "U5" ), wxS( "10k" ), User_20, true, "TRUE", "FALSE" } };

    for( const CASE& c : cases )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( wxS( "test" ), wxS( "part" ) ) );
        footprint->SetReference( c.reference );
        footprint->SetValue( c.value );
        footprint->Reference().SetLayer( F_SilkS );
        footprint->Value().SetLayer( c.valueLayer );
        footprint->Value().SetVisible( c.isValueVisible );
        board.Add( footprint, ADD_MODE::APPEND );
    }

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "Components6", "Data" );

    size_t index = 0;

    for( size_t at = 0; at + 4 <= data.size() && index < std::size( cases ); index++ )
    {
        const uint32_t                           length = u32At( data, at ) & 0x00FFFFFF;
        const std::map<std::string, std::string> record = propertiesAt( data, at + 4, length );
        at += 4 + length;

        BOOST_TEST_CONTEXT( "component " << index )
        {
            BOOST_CHECK_EQUAL( record.at( "NAMEON" ), cases[index].nameOn );
            BOOST_CHECK_EQUAL( record.at( "COMMENTON" ), cases[index].commentOn );
        }
    }

    BOOST_CHECK_EQUAL( index, std::size( cases ) );
}

/// A text is a special string on import only where Altium would fill it in: a name of its own, or a parameter of the
/// project. Every other stays as written, point and quotes included (#1322)
BOOST_AUTO_TEST_CASE( TextsWithAPointStayAsWritten )
{
    const std::vector<wxString> contents = { wxS( ".5 mm" ), wxS( ".x" ), wxS( "..." ), wxS( "TOL '.x'" ),
                                             wxS( ".MYVAR" ) };
    BOARD                       board;
    board.SetCopperLayerCount( 2 );
    int row = 0;

    for( const wxString& content : contents )
    {
        PCB_TEXT* text = new PCB_TEXT( &board );
        text->SetLayer( F_SilkS );
        text->SetText( content );
        text->SetTextSize( VECTOR2I( MM, MM ) );
        text->SetTextPos( VECTOR2I( 10 * MM, ( 10 + 3 * row++ ) * MM ) );
        board.Add( text );
    }

    const wxFileName     path = tempBoard( wxS( "kictium_pcbdoc_points" ) );
    ALTIUM_PCBDOC_WRITER writer;
    writer.Write( path.GetFullPath(), board );
    BOOST_CHECK( writer.GetLosses().empty()
                 || !writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::TEXT_TAKEN_AS_SPECIAL_STRING ) ) );

    wxFileName project( path );
    project.SetExt( wxS( "PrjPcb" ) );
    wxFFile file( project.GetFullPath(), wxS( "w" ) );
    file.Write( wxS( "[Design]\nVersion=1.0\n\n[Parameter1]\nName=MyVar\nValue=HELLO\n" ) );
    file.Close();

    auto texts = [&]( bool aHasProject, wxString& aReport )
    {
        PCB_IO_ALTIUM_DESIGNER plugin;
        WX_STRING_REPORTER     reporter;
        plugin.SetReporter( &reporter );

        std::map<std::string, UTF8> properties;

        if( aHasProject )
            properties["project_file"] = project.GetFullPath().ToStdString();

        std::unique_ptr<BOARD> read( plugin.LoadBoard( path.GetFullPath(), &properties ) );
        std::set<wxString>     found;

        for( const BOARD_ITEM* item : read->Drawings() )
        {
            if( const PCB_TEXT* text = dynamic_cast<const PCB_TEXT*>( item ) )
                found.insert( text->GetText() );
        }

        aReport = reporter.GetMessages();
        return found;
    };

    wxString           report;
    std::set<wxString> found = texts( false, report );

    for( const wxString& content : contents )
        BOOST_CHECK_MESSAGE( found.count( content ), content << " did not come back as written" );

    BOOST_CHECK_MESSAGE( report.Contains( wxS( "5 texts name no special string" ) ), report );

    found = texts( true, report );

    for( const wxString& content : contents )
    {
        const wxString expected = content == wxS( ".MYVAR" ) ? wxString( wxS( "${MYVAR}" ) ) : content;
        BOOST_CHECK_MESSAGE( found.count( expected ), expected << " was not read with the project" );
    }

    BOOST_CHECK_MESSAGE( !report.Contains( wxS( "name no special string" ) ), report );

    wxRemoveFile( path.GetFullPath() );
    wxRemoveFile( project.GetFullPath() );
}


/// A literal text that is one of Altium's special strings is read as one, by Altium too: the export says so (#1322)
BOOST_AUTO_TEST_CASE( LiteralSpecialStringIsReported )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );

    for( const wxString& content : { wxString( wxS( ".Layer_Name" ) ), wxString( wxS( "ON '.Layer_Name'" ) ) } )
    {
        PCB_TEXT* text = new PCB_TEXT( &board );
        text->SetLayer( F_SilkS );
        text->SetText( content );
        text->SetTextSize( VECTOR2I( MM, MM ) );
        board.Add( text );
    }

    std::map<wxString, int> losses;
    std::unique_ptr<BOARD>  back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_literal" ), &losses, &back );

    BOOST_CHECK_EQUAL( losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::TEXT_TAKEN_AS_SPECIAL_STRING )], 2 );
}


/// A text box comes back aligned as it was written, in all nine ways (#1338)
BOOST_AUTO_TEST_CASE( TextBoxesKeepTheirAlignment )
{
    BOARD board;
    board.SetCopperLayerCount( 2 );
    std::map<wxString, std::pair<GR_TEXT_H_ALIGN_T, GR_TEXT_V_ALIGN_T>> written;
    int                                                                 index = 0;

    for( GR_TEXT_H_ALIGN_T across : { GR_TEXT_H_ALIGN_LEFT, GR_TEXT_H_ALIGN_CENTER, GR_TEXT_H_ALIGN_RIGHT } )
    {
        for( GR_TEXT_V_ALIGN_T up : { GR_TEXT_V_ALIGN_TOP, GR_TEXT_V_ALIGN_CENTER, GR_TEXT_V_ALIGN_BOTTOM } )
        {
            const wxString name = wxString::Format( wxS( "BOX%d" ), index );
            PCB_TEXTBOX*   box = new PCB_TEXTBOX( &board );
            box->SetLayer( F_SilkS );
            box->SetStart( VECTOR2I( 10 * MM, ( 10 + 8 * index ) * MM ) );
            box->SetEnd( VECTOR2I( 22 * MM, ( 16 + 8 * index ) * MM ) );
            box->SetTextSize( VECTOR2I( MM, MM ) );
            box->SetText( name );
            box->SetHorizJustify( across );
            box->SetVertJustify( up );
            box->SetBorderEnabled( false );
            board.Add( box );
            written[name] = { across, up };
            index++;
        }
    }

    std::unique_ptr<BOARD> back;
    roundTripBoard( board, wxS( "kictium_pcbdoc_box_alignment" ), nullptr, &back );
    int count = 0;

    for( const BOARD_ITEM* item : back->Drawings() )
    {
        const PCB_TEXTBOX* box = dynamic_cast<const PCB_TEXTBOX*>( item );

        if( !box || !written.count( box->GetText() ) )
            continue;

        count++;

        BOOST_TEST_CONTEXT( box->GetText() )
        {
            BOOST_CHECK_EQUAL( box->GetHorizJustify(), written[box->GetText()].first );
            BOOST_CHECK_EQUAL( box->GetVertJustify(), written[box->GetText()].second );
        }
    }

    BOOST_CHECK_EQUAL( count, 9 );
}


/// Altium holds an unplated hole to its clearance rule, KiCad only to the hole clearance: copper between the two passes
/// here and fails Altium's rule check, so the export counts it and says where the first is (#1231)
BOOST_AUTO_TEST_CASE( CopperNearAnUnplatedHoleIsReported )
{
    constexpr int CLEARANCE = 500000;      // 0.5 mm, the net class's
    constexpr int HOLE_CLEARANCE = 250000; // what KiCad holds copper to
    constexpr int HOLE = 2 * MM;
    constexpr int WIDTH = 200000;

    BOARD board;
    board.SetCopperLayerCount( 2 );
    addRectangleOutline( board );
    board.GetDesignSettings().m_HoleClearance = HOLE_CLEARANCE;
    board.GetDesignSettings().m_NetSettings->GetDefaultNetclass()->SetClearance( CLEARANCE );

    NETINFO_ITEM* net = addNet( board, wxS( "SIG" ) );
    FOOTPRINT*    holes = addFootprint( board, wxS( "H1" ), wxS( "Holes" ), VECTOR2I( 0, 0 ) );
    PAD*          hole = addPad( *holes, wxEmptyString, VECTOR2I( 0, 0 ), PAD_ATTRIB::NPTH, PAD_SHAPE::CIRCLE,
                                 VECTOR2I( HOLE / 2, HOLE / 2 ), nullptr );
    hole->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
    hole->SetDrillSize( VECTOR2I( HOLE, HOLE ) );

    // A track whose edge is aGap from the hole's, on the side aSide
    auto addTrackAt = [&]( int aGap, const VECTOR2I& aSide )
    {
        const int      offset = HOLE / 2 + aGap + WIDTH / 2;
        const VECTOR2I along( aSide.y, aSide.x );
        PCB_TRACK*     track = new PCB_TRACK( &board );
        track->SetStart( aSide * offset - along * MM );
        track->SetEnd( aSide * offset + along * MM );
        track->SetWidth( WIDTH );
        track->SetLayer( F_Cu );
        track->SetNet( net );
        board.Add( track );
    };

    addTrackAt( 300000, VECTOR2I( 1, 0 ) );  // allowed here, not in Altium: reported
    addTrackAt( 100000, VECTOR2I( -1, 0 ) ); // DRC reports this one already
    addTrackAt( 700000, VECTOR2I( 0, 1 ) );  // allowed by both

    // A via and another footprint's pad, both 0.3 mm from the hole
    PCB_VIA* via = new PCB_VIA( &board );
    via->SetViaType( VIATYPE::THROUGH );
    via->SetPosition( VECTOR2I( 0, -( HOLE / 2 + 300000 + 300000 ) ) );
    via->SetWidth( PADSTACK::ALL_LAYERS, 600000 );
    via->SetDrill( 300000 );
    via->SetNet( net );
    board.Add( via );

    FOOTPRINT* part = addFootprint( board, wxS( "R1" ), wxS( "Part" ), VECTOR2I( 2 * MM, 2 * MM ) );
    const int  diagonal = KiROUND( ( HOLE / 2 + 300000 + MM / 2 ) / std::sqrt( 2.0 ) );
    addPad( *part, wxS( "1" ), VECTOR2I( diagonal, diagonal ), PAD_ATTRIB::SMD, PAD_SHAPE::CIRCLE, VECTOR2I( MM, MM ),
            net );

    std::map<wxString, int> losses;
    roundTripBoard( board, wxS( "kictium_pcbdoc_near_unplated_hole" ), &losses );

    const wxString reason = AltiumPcbLossText( ALTIUM_PCB_LOSS::COPPER_NEAR_UNPLATED_HOLE );
    wxString       found;
    int            count = 0;

    for( const auto& [text, number] : losses )
    {
        if( text.StartsWith( reason ) )
        {
            found = text;
            count += number;
        }
    }

    BOOST_CHECK_EQUAL( count, 3 );
    BOOST_CHECK_MESSAGE( found.Contains( wxS( "first at the hole at 0.000, 0.000 mm" ) ), found.utf8_string() );
}


/// Altium compares what the schematic's component and the board's say of a part, so the board's has the symbol's
/// library, name, description and parameters, as they came from the schematic's half of the program
BOOST_AUTO_TEST_CASE( ALinkedPartHasWhatTheSchematicSaysOfIt )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    addRectangleOutline( *board );

    FOOTPRINT* footprint = new FOOTPRINT( board.get() );
    footprint->SetReference( wxS( "U1" ) );

    KIID_PATH path;
    path.push_back( KIID() );
    footprint->SetPath( path );
    board->Add( footprint );

    ALTIUM_BOARD_LINKS links;
    links.m_parts[path.AsString()] = wxS( "\\ABCDEFGH" );
    links.m_netNames[wxS( "/Sig" )] = wxS( "/Sig_2" ); // its own kind of line in the text

    ALTIUM_PART_SOURCE& source = links.m_sources[wxS( "\\ABCDEFGH" )];
    source.m_library = wxS( "Device.SchLib" );
    source.m_symbol = wxS( "R_Small" );
    source.m_description = wxS( "Resistor, a back\\slash\tand a tab" );
    source.m_componentKind = 5;
    source.m_parameters = { { wxS( "Tolerance" ), wxString::FromUTF8( "\xC2\xB1"
                                                                      "1%" ) },
                            { wxS( "Note" ), wxS( "two\nlines" ) },
                            { wxS( "Empty" ), wxEmptyString } };

    const ALTIUM_BOARD_LINKS passed = ALTIUM_BOARD_LINKS::FromText( links.ToText() );
    BOOST_CHECK( passed.m_parts == links.m_parts );
    BOOST_CHECK( passed.m_netNames == links.m_netNames );
    BOOST_REQUIRE_EQUAL( passed.m_sources.size(), 1u );

    const ALTIUM_PART_SOURCE& read = passed.m_sources.begin()->second;
    BOOST_CHECK( read.m_library == source.m_library );
    BOOST_CHECK( read.m_symbol == source.m_symbol );
    BOOST_CHECK( read.m_description == source.m_description );
    BOOST_CHECK( read.m_parameters == source.m_parameters );
    BOOST_CHECK_EQUAL( read.m_componentKind, 5 );

    ALTIUM_PCBDOC_WRITER writer;
    writer.SetLinks( passed );

    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    const std::vector<uint8_t> components = streamBytes( file, "Components6", "Data" );
    const auto                 component = propertiesAt( components, 4, u32At( components, 0 ) & 0x00FFFFFF );

    BOOST_CHECK_EQUAL( component.at( "SOURCEUNIQUEID" ), "\\ABCDEFGH" );
    BOOST_CHECK_EQUAL( component.at( "SOURCECOMPONENTLIBRARY" ), "Device.SchLib" );
    BOOST_CHECK_EQUAL( component.at( "SOURCELIBREFERENCE" ), "R_Small" );
    // the schematic's kind, whatever the footprint says of itself
    BOOST_CHECK_EQUAL( component.at( "COMPONENTKINDVERSION2" ), "5" );
    BOOST_CHECK( component.count( "SOURCEDESCRIPTION" ) );
    BOOST_REQUIRE( component.count( "UNIQUEID" ) );

    const std::vector<uint8_t>                      data = streamBytes( file, "PrimitiveParameters", "Data" );
    std::vector<std::map<std::string, std::string>> records;

    for( size_t at = 0; at + 4 <= data.size(); )
    {
        const uint32_t length = u32At( data, at ) & 0x00FFFFFF;
        records.push_back( propertiesAt( data, at + 4, length ) );
        at += 4 + length;
    }

    // three groups, the last with the parameters that follow it
    BOOST_CHECK_EQUAL( u32At( streamBytes( file, "PrimitiveParameters", "Header" ), 0 ), 3u );
    BOOST_REQUIRE_EQUAL( records.size(), 6u );
    BOOST_CHECK_EQUAL( records[0].at( "APPURTENANCE" ), "Footprint" );
    BOOST_CHECK_EQUAL( records[1].at( "APPURTENANCE" ), "System" );
    BOOST_CHECK_EQUAL( records[2].at( "COUNT" ), "3" );

    for( int group = 0; group < 3; group++ )
    {
        BOOST_CHECK_EQUAL( records[group].at( "PRIMITIVEID" ), component.at( "UNIQUEID" ) );
        BOOST_CHECK_EQUAL( records[group].at( "ID" ), "Component#0" );
    }

    BOOST_CHECK_EQUAL( records[3].at( "NAME" ), "Tolerance" );
    BOOST_CHECK_EQUAL( records[3].at( "ISIMPORTED" ), "TRUE" );
    BOOST_CHECK( records[3].count( "UNICODE__VALUE" ) == 0 ); // Latin-1 holds it
    // a line end is a space in the plain value and its own code beside it, which Altium shows as the schematic does
    BOOST_CHECK_EQUAL( records[4].at( "VALUE" ), "two lines" );
    BOOST_CHECK_EQUAL( records[4].at( "UNICODE__VALUE" ), "116,119,111,10,108,105,110,101,115" );
    BOOST_CHECK_EQUAL( records[5].at( "NAME" ), "Empty" );
}


// Altium shows UNICODE__VALUE only when it has as many characters as VALUE has after Altium trimmed it, and saves
// VALUE alone otherwise; VALUE may be longer than a binary record's 255 characters
BOOST_AUTO_TEST_CASE( LongParameterWithUnicodeHasAValueAsLongAsItsCodes )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    addRectangleOutline( *board );

    FOOTPRINT* footprint = new FOOTPRINT( board.get() );
    footprint->SetReference( wxS( "U1" ) );

    KIID_PATH path;
    path.push_back( KIID() );
    footprint->SetPath( path );
    board->Add( footprint );

    ALTIUM_BOARD_LINKS links;
    links.m_parts[path.AsString()] = wxS( "\\ABCDEFGH" );

    const wxString quoted = wxString( wxUniChar( 0x201C ) ) + wxString( 'x', 271 ) + wxString( wxUniChar( 0x201D ) );
    const wxString spaced = wxString( wxUniChar( 0x201C ) ) + wxS( "ends in spaces  " );
    const wxString beyond = wxString( wxS( "clef " ) ) + wxString( wxUniChar( 0x1D11E ) );
    const wxString plain = wxString( 'y', 600 );

    links.m_sources[wxS( "\\ABCDEFGH" )].m_parameters = { { wxS( "Quoted" ), quoted },
                                                          { wxS( "Spaced" ), wxS( " " ) + spaced },
                                                          { wxS( "Beyond" ), beyond },
                                                          { wxS( "Plain" ), plain } };

    ALTIUM_PCBDOC_WRITER writer;
    writer.SetLinks( links );

    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = streamBytes( file, "PrimitiveParameters", "Data" );

    std::vector<std::map<std::string, std::string>> records;

    for( size_t at = 0; at + 4 <= data.size(); )
    {
        const uint32_t length = u32At( data, at ) & 0x00FFFFFF;
        records.push_back( propertiesAt( data, at + 4, length ) );
        at += 4 + length;
    }

    BOOST_REQUIRE_EQUAL( records.size(), 7u );

    const auto readBack = [&]( const std::map<std::string, std::string>& aRecord )
    {
        std::map<wxString, wxString> properties;

        for( const auto& [key, value] : aRecord )
            properties[wxString( key )] = wxString( value.c_str(), wxConvISO8859_1 );

        return ALTIUM_PROPS_UTILS::ReadUnicodeString( properties, wxS( "VALUE" ), wxEmptyString );
    };

    const auto codeCount = []( const std::string& aCodes )
    {
        return static_cast<size_t>( std::count( aCodes.begin(), aCodes.end(), ',' ) + 1 );
    };

    for( int i = 3; i < 6; i++ )
        BOOST_CHECK_EQUAL( records[i].at( "VALUE" ).size(), codeCount( records[i].at( "UNICODE__VALUE" ) ) );

    BOOST_CHECK_EQUAL( records[3].at( "VALUE" ).size(), 273u );
    BOOST_CHECK( readBack( records[3] ) == quoted );

    // both are trimmed, as Altium trims VALUE before it counts
    wxString trimmed = spaced;
    trimmed.Trim();
    BOOST_CHECK( readBack( records[4] ) == trimmed );

    // two units of UTF-16, and a VALUE of two characters for them
    BOOST_CHECK_EQUAL( records[5].at( "UNICODE__VALUE" ), "99,108,101,102,32,55348,56606" );
    BOOST_CHECK( readBack( records[5] ) == beyond );

    BOOST_CHECK( records[6].at( "VALUE" ) == std::string( 600, 'y' ) );
    BOOST_CHECK( records[6].count( "UNICODE__VALUE" ) == 0 );
}


// "|" ends a property, so none may reach the file: VALUE has "_" for it, and UNICODE__VALUE the character itself,
// which is what a reader takes
BOOST_AUTO_TEST_CASE( SeparatorInATextDoesNotEndItsProperty )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    addRectangleOutline( *board );

    FOOTPRINT* footprint = new FOOTPRINT( board.get() );
    footprint->SetReference( wxS( "U1" ) );
    footprint->SetFPID( LIB_ID( wxS( "Lib" ), wxS( "R|1" ) ) );

    KIID_PATH path;
    path.push_back( KIID() );
    footprint->SetPath( path );
    board->Add( footprint );

    ALTIUM_BOARD_LINKS links;
    links.m_parts[path.AsString()] = wxS( "\\ABCDEFGH" );

    const wxString longText = wxString( 'x', 300 ) + wxS( "|PRIMITIVEID=NONE" );
    links.m_sources[wxS( "\\ABCDEFGH" )].m_parameters = { { wxS( "Value|Tolerance" ), wxS( "10k|1%" ) },
                                                          { wxS( "Long" ), longText } };

    ALTIUM_PCBDOC_WRITER writer;
    writer.SetLinks( links );

    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );

    const auto readBack = []( const std::map<std::string, std::string>& aRecord, const wxString& aKey )
    {
        std::map<wxString, wxString> properties;

        for( const auto& [key, value] : aRecord )
            properties[wxString( key )] = wxString( value.c_str(), wxConvISO8859_1 );

        return ALTIUM_PROPS_UTILS::ReadUnicodeString( properties, aKey, wxEmptyString );
    };

    const std::vector<uint8_t> components = streamBytes( file, "Components6", "Data" );
    const auto                 component = propertiesAt( components, 4, u32At( components, 0 ) & 0x00FFFFFF );

    BOOST_CHECK_EQUAL( component.at( "PATTERN" ), "R_1" );
    BOOST_CHECK( readBack( component, wxS( "PATTERN" ) ) == wxS( "R|1" ) );

    const std::vector<uint8_t>                      data = streamBytes( file, "PrimitiveParameters", "Data" );
    std::vector<std::map<std::string, std::string>> records;

    for( size_t at = 0; at + 4 <= data.size(); )
    {
        const uint32_t length = u32At( data, at ) & 0x00FFFFFF;
        records.push_back( propertiesAt( data, at + 4, length ) );
        at += 4 + length;
    }

    BOOST_REQUIRE_EQUAL( records.size(), 5u );
    BOOST_CHECK_EQUAL( records[3].at( "NAME" ), "Value_Tolerance" );
    BOOST_CHECK( readBack( records[3], wxS( "NAME" ) ) == wxS( "Value|Tolerance" ) );
    BOOST_CHECK_EQUAL( records[3].at( "VALUE" ), "10k_1%" );
    BOOST_CHECK( readBack( records[3], wxS( "VALUE" ) ) == wxS( "10k|1%" ) );
    BOOST_CHECK( readBack( records[4], wxS( "VALUE" ) ) == longText );
    BOOST_CHECK( records[4].count( "PRIMITIVEID" ) == 0 );
}


// A footprint the schematic does not have says its kind itself: Standard (No BOM) where it is left out of the bill of
// materials, and a net tie's own kind in and out of it; read back, each is left out or not as it was (#1355)
BOOST_AUTO_TEST_CASE( FootprintsLeftOutOfTheBillOfMaterialsStayOutOfIt )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    addRectangleOutline( *board );

    auto add = [&]( const wxString& aReference, bool aIsTie, bool aIsLeftOut )
    {
        FOOTPRINT* footprint = new FOOTPRINT( board.get() );
        footprint->SetReference( aReference );

        if( aIsTie )
            footprint->SetKeywords( wxS( "net tie" ) );

        footprint->SetExcludedFromBOM( aIsLeftOut );
        board->Add( footprint );
    };

    add( wxS( "R1" ), false, false );
    add( wxS( "R2" ), false, true );
    add( wxS( "NT3" ), true, true );
    add( wxS( "NT4" ), true, false );

    ALTIUM_PCBDOC_WRITER       writer;
    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> components = streamBytes( file, "Components6", "Data" );

    std::map<std::string, std::string> kinds;

    for( size_t at = 0; at + 4 <= components.size(); )
    {
        const uint32_t length = u32At( components, at ) & 0x00FFFFFF;
        const auto     component = propertiesAt( components, at + 4, length );
        const auto     kind =
                component.find( component.count( "COMPONENTKIND" ) ? "COMPONENTKIND" : "COMPONENTKINDVERSION2" );

        kinds[component.at( "SOURCEDESIGNATOR" )] = kind == component.end() ? "<none>" : kind->second;
        at += 4 + length;
    }

    BOOST_CHECK_EQUAL( kinds["R1"], "<none>" );
    BOOST_CHECK_EQUAL( kinds["R2"], "5" );
    BOOST_CHECK_EQUAL( kinds["NT3"], "4" );
    BOOST_CHECK_EQUAL( kinds["NT4"], "3" );

    wxFileName path( wxFileName::GetTempDir(), wxS( "bill-of-materials.PcbDoc" ) );
    BOOST_REQUIRE( wxFFile( path.GetFullPath(), wxS( "wb" ) ).Write( bytes.data(), bytes.size() ) == bytes.size() );

    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    wxRemoveFile( path.GetFullPath() );
    BOOST_REQUIRE_EQUAL( back->Footprints().size(), 4u );

    for( const FOOTPRINT* footprint : back->Footprints() )
    {
        BOOST_CHECK_EQUAL( footprint->IsExcludedFromBOM(),
                           footprint->GetReference() == wxS( "R2" ) || footprint->GetReference() == wxS( "NT3" ) );
    }

    // written again, the net ties are still net ties
    const std::vector<uint8_t> again = ALTIUM_PCBDOC_WRITER().Serialize( *back );
    ALTIUM_PCB_COMPOUND_FILE   secondFile( again.data(), again.size() );
    const std::vector<uint8_t> second = streamBytes( secondFile, "Components6", "Data" );

    for( size_t at = 0; at + 4 <= second.size(); )
    {
        const uint32_t length = u32At( second, at ) & 0x00FFFFFF;
        const auto     component = propertiesAt( second, at + 4, length );
        const auto     kind =
                component.find( component.count( "COMPONENTKIND" ) ? "COMPONENTKIND" : "COMPONENTKINDVERSION2" );

        BOOST_CHECK_EQUAL( kind == component.end() ? "<none>" : kind->second,
                           kinds[component.at( "SOURCEDESIGNATOR" )] );
        at += 4 + length;
    }
}


// Each kind is written on the board in the field Altium writes it in on a sheet, alone, and read back is in the bill
// of materials or out of it as it is in Altium's parts list (#1355)
BOOST_AUTO_TEST_CASE( EachComponentKindIsWrittenInItsOwnField )
{
    const std::vector<std::string> fields = { "",
                                              "COMPONENTKIND",
                                              "COMPONENTKIND",
                                              "COMPONENTKIND",
                                              "COMPONENTKIND",
                                              "COMPONENTKINDVERSION2",
                                              "COMPONENTKINDVERSION3" };
    std::unique_ptr<BOARD>         board = std::make_unique<BOARD>();
    addRectangleOutline( *board );
    ALTIUM_BOARD_LINKS links;

    for( int kind = 0; kind < static_cast<int>( fields.size() ); kind++ )
    {
        FOOTPRINT* footprint = new FOOTPRINT( board.get() );
        footprint->SetReference( wxString::Format( wxS( "K%d" ), kind ) );

        KIID_PATH path;
        path.push_back( KIID() );
        footprint->SetPath( path );
        board->Add( footprint );

        const wxString part = wxString::Format( wxS( "\\ABCDEFG%d" ), kind );
        links.m_parts[path.AsString()] = part;
        links.m_sources[part].m_symbol = wxS( "Part" );
        links.m_sources[part].m_componentKind = kind;
    }

    ALTIUM_PCBDOC_WRITER writer;
    writer.SetLinks( links );

    const std::vector<uint8_t> bytes = writer.Serialize( *board );
    ALTIUM_PCB_COMPOUND_FILE   file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> components = streamBytes( file, "Components6", "Data" );
    size_t                     count = 0;

    for( size_t at = 0; at + 4 <= components.size(); count++ )
    {
        const uint32_t length = u32At( components, at ) & 0x00FFFFFF;
        const auto     component = propertiesAt( components, at + 4, length );
        const int      kind = std::stoi( component.at( "SOURCEDESIGNATOR" ).substr( 1 ) );
        at += 4 + length;

        for( const char* field : { "COMPONENTKIND", "COMPONENTKINDVERSION2", "COMPONENTKINDVERSION3" } )
        {
            BOOST_TEST_CONTEXT( "kind " << kind << " field " << field )
            {
                BOOST_CHECK_EQUAL( component.count( field ), fields[kind] == field ? 1u : 0u );

                if( fields[kind] == field )
                    BOOST_CHECK_EQUAL( component.at( field ), std::to_string( kind ) );
            }
        }
    }

    BOOST_CHECK_EQUAL( count, fields.size() );

    wxFileName path( wxFileName::GetTempDir(), wxS( "component-kinds.PcbDoc" ) );
    BOOST_REQUIRE( wxFFile( path.GetFullPath(), wxS( "wb" ) ).Write( bytes.data(), bytes.size() ) == bytes.size() );

    PCB_IO_ALTIUM_DESIGNER plugin;
    std::unique_ptr<BOARD> back = plugin.LoadBoard( path.GetFullPath(), nullptr );
    wxRemoveFile( path.GetFullPath() );
    BOOST_REQUIRE_EQUAL( back->Footprints().size(), fields.size() );

    for( const FOOTPRINT* footprint : back->Footprints() )
    {
        const wxString reference = footprint->GetReference();

        BOOST_CHECK_MESSAGE(
                footprint->IsExcludedFromBOM()
                        == ( reference == wxS( "K2" ) || reference == wxS( "K4" ) || reference == wxS( "K5" ) ),
                reference );
    }
}


// Altium has no "Do not populate" on a part, and no variant is written: the report counts both (#1357)
BOOST_AUTO_TEST_CASE( ExportReportCountsFootprintsNotToBePopulatedAndVariants )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    addRectangleOutline( *board );

    for( const bool isNotPopulated : { true, true, false } )
    {
        FOOTPRINT* footprint = new FOOTPRINT( board.get() );
        footprint->SetDNP( isNotPopulated );
        board->Add( footprint );
    }

    board->AddVariant( wxS( "Lite" ) );

    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_dnp" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory );

    const ALTIUM_EXPORT_REPORT report = ExportBoardToAltium( *board, directory, wxS( "report" ), {} );
    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );

    auto countOf = [&]( const wxString& aPhrase )
    {
        int count = 0;

        for( const auto& [reason, number] : report.m_losses )
        {
            if( reason.Contains( aPhrase ) )
                count += number;
        }

        return count;
    };

    BOOST_CHECK_EQUAL( countOf( wxS( "marked Do not populate" ) ), 2 );
    BOOST_CHECK_EQUAL( countOf( wxS( "design variants" ) ), 1 );
}


BOOST_AUTO_TEST_SUITE_END()
