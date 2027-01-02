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

/**
 * @file test_altium_pcb_import.cpp
 * Test suite for import of Altium PCB files
 */

#include <pcb_utils/board_test_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>
#include <pcb/pcb_io/pcb_io_mgr.h>
#include <pcb/pcb_io/altium/pcb_io_altium_circuit_studio.h>
#include <pcb/pcb_io/altium/altium_pcb.h>
#include <pcb/pcb_io/altium/altium_pcb_compound_file.h>
#include <pcb/pcb_io/altium/altium_parser_pcb.h>

#include <base_units.h>
#include <compoundfilereader.h>

#include <board.h>
#include <convert_shape_list_to_polygon.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <board_stackup_manager/board_stackup.h>
#include <common.h>
#include <core/utf8.h>
#include <eda_text.h>
#include <embedded_files.h>
#include <ki_exception.h>
#include <netinfo.h>
#include <netclass.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb_shape.h>
#include <pcb_generator.h>
#include <generators/pcb_tuning_pattern.h>
#include <geometry/shape_line_chain.h>
#include <project.h>
#include <wx/ffile.h>
#include <reporter.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <project/net_settings.h>
#include <settings/settings_manager.h>
#include <zone.h>
#include <zone_filler.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>


// The importer's outline builder (altium_pcb.cpp)
void HelperShapeLineChainFromAltiumVertices( SHAPE_LINE_CHAIN& aLine, const std::vector<ALTIUM_VERTICE>& aVertices );


struct ALTIUM_PCB_IMPORT_FIXTURE
{
    ALTIUM_PCB_IMPORT_FIXTURE() = default;

    static void parseExtendedPrimitiveInformation( ALTIUM_PCB& aImporter, const ALTIUM_PCB_COMPOUND_FILE& aFile,
                                                   const CFB::COMPOUND_FILE_ENTRY* aEntry )
    {
        aImporter.ParseExtendedPrimitiveInformationData( aFile, aEntry );
    }

    static std::vector<std::pair<PCB_LAYER_ID, int>> getMaskExpansions( ALTIUM_PCB& aImporter, ALTIUM_RECORD aType,
                                                                        int aPrimitiveIndex, ALTIUM_LAYER aLayer )
    {
        return aImporter.HelperGetSolderAndPasteMaskExpansions( aType, aPrimitiveIndex, aLayer );
    }

    static void convertConnectedArc( ALTIUM_PCB& aImporter, const AARC6& aArc, PCB_LAYER_ID aLayer )
    {
        aImporter.m_altiumToKicadNetcodes = { NETINFO_LIST::UNCONNECTED };
        aImporter.ConvertArcs6ToBoardItemOnLayer( aArc, aLayer );
    }

    static PAD* convertVia( ALTIUM_PCB& aImporter, FOOTPRINT& aFootprint, const AVIA6& aVia )
    {
        return aImporter.ConvertVias6ToFootprintItem( &aFootprint, aVia );
    }

    static void reportTwoSidedMaskPads( ALTIUM_PCB& aImporter ) { aImporter.HelperReportTwoSidedMaskPads(); }

    static void removeRedundantTracks( ALTIUM_PCB& aImporter ) { aImporter.HelperRemoveRedundantTracks(); }

    static std::vector<const ZONE*> collectRuleAreas( const BOARD& aBoard )
    {
        std::vector<const ZONE*> ruleAreas;

        for( const ZONE* zone : aBoard.Zones() )
        {
            if( zone->GetIsRuleArea() )
                ruleAreas.push_back( zone );
        }

        for( const FOOTPRINT* footprint : aBoard.Footprints() )
        {
            for( const ZONE* zone : footprint->Zones() )
            {
                if( zone->GetIsRuleArea() )
                    ruleAreas.push_back( zone );
            }
        }

        return ruleAreas;
    }

    static bool placeStrokeText( ALTIUM_PCB& aImporter, const ATEXT6& aElem, EDA_TEXT* aText )
    {
        return aImporter.HelperPlaceStrokeTextOnAltiumInk( aElem, aText );
    }

    static void convertFootprintText( ALTIUM_PCB& aImporter, FOOTPRINT& aFootprint, const ATEXT6& aElem )
    {
        aImporter.ConvertTexts6ToFootprintItemOnLayer( &aFootprint, aElem, F_SilkS );
    }

    static int getNetCode( ALTIUM_PCB& aImporter, const std::vector<int>& aNetcodes, uint16_t aId )
    {
        aImporter.m_altiumToKicadNetcodes = aNetcodes;
        return aImporter.GetNetCode( aId );
    }

    PCB_IO_ALTIUM_DESIGNER m_altiumPlugin;
};


BOOST_FIXTURE_TEST_SUITE( AltiumPcbImport, ALTIUM_PCB_IMPORT_FIXTURE )


// An Altium net id equal to the number of known nets used to index one past the end
BOOST_AUTO_TEST_CASE( NetCodeRejectsIdPastEnd )
{
    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

    const std::vector<int> netcodes = { 1, 2, 3 };

    BOOST_CHECK_EQUAL( getNetCode( importer, netcodes, 2 ), 3 );
    BOOST_CHECK_THROW( getNetCode( importer, netcodes, 3 ), IO_ERROR );
    BOOST_CHECK_EQUAL( getNetCode( importer, netcodes, ALTIUM_NET_UNCONNECTED ), NETINFO_LIST::UNCONNECTED );
}


BOOST_AUTO_TEST_CASE( DimensionBoldPropertyParsing )
{
    std::string properties = "|BOLD=TRUE|TEXTLINEWIDTH=6mil";
    properties.push_back( '\0' );

    const uint16_t recordHeader = 1;
    const uint32_t propertySize = static_cast<uint32_t>( properties.size() );
    const size_t   recordSize = sizeof( recordHeader ) + sizeof( propertySize ) + properties.size();

    std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );

    std::memcpy( content.get(), &recordHeader, sizeof( recordHeader ) );
    std::memcpy( content.get() + sizeof( recordHeader ), &propertySize, sizeof( propertySize ) );
    std::memcpy( content.get() + sizeof( recordHeader ) + sizeof( propertySize ), properties.data(),
                 properties.size() );

    ALTIUM_BINARY_PARSER reader( content, recordSize );
    ADIMENSION6          dimension( reader );

    BOOST_CHECK( dimension.textbold );
    BOOST_CHECK_EQUAL( dimension.textlinewidth, pcbIUScale.mmToIU( 0.1524 ) );
    BOOST_CHECK( !reader.HasParsingError() );
    BOOST_CHECK_EQUAL( reader.GetRemainingBytes(), 0 );
}


// Altium stores no per-component mounting style, so derive it from the pads.  Leaving it unset
// drops every footprint from SMD-only placement files and from ODB++/IPC-2581 mount type
BOOST_AUTO_TEST_CASE( FootprintMountingStyleDerivedFromPads )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/HiFive/HiFive1.B01.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );
    BOOST_REQUIRE( board );
    BOOST_REQUIRE( !board->Footprints().empty() );

    int smd = 0;
    int throughHole = 0;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        const int expected = footprint->GetLikelyAttribute();
        const int actual = footprint->GetAttributes() & ( FP_SMD | FP_THROUGH_HOLE );

        // Matching the footprint checker's own heuristic is what keeps DRC from reporting a type
        // mismatch on every footprint we just imported
        BOOST_CHECK_MESSAGE( actual == expected,
                             wxString::Format( wxT( "Footprint %s has mounting style %d, expected %d" ),
                                               footprint->GetReference(), actual, expected ) );

        if( expected == FP_SMD )
            smd++;
        else if( expected == FP_THROUGH_HOLE )
            throughHole++;
    }

    // Guard against the loop above passing because nothing was classified at all
    BOOST_CHECK_GT( smd, 0 );
    BOOST_CHECK_GT( throughHole, 0 );
}


BOOST_AUTO_TEST_CASE( ArcMaskExpansionUsesArcMetadata )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    ALTIUM_PCB_COMPOUND_FILE        file( wxString::FromUTF8( dataPath.c_str() ) );
    const CFB::COMPOUND_FILE_ENTRY* data = file.FindStream( { "ExtendedPrimitiveInformation", "Data" } );

    BOOST_REQUIRE( data );

    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

    parseExtendedPrimitiveInformation( importer, file, data );

    std::vector<std::pair<PCB_LAYER_ID, int>> front =
            getMaskExpansions( importer, ALTIUM_RECORD::ARC, 6, ALTIUM_LAYER::TOP_LAYER );

    BOOST_REQUIRE_EQUAL( front.size(), 1 );
    BOOST_CHECK_EQUAL( front[0].first, F_Paste );
    BOOST_CHECK_EQUAL( front[0].second, pcbIUScale.mmToIU( -1.0 ) );

    std::vector<std::pair<PCB_LAYER_ID, int>> back =
            getMaskExpansions( importer, ALTIUM_RECORD::ARC, 70, ALTIUM_LAYER::BOTTOM_LAYER );

    BOOST_REQUIRE_EQUAL( back.size(), 1 );
    BOOST_CHECK_EQUAL( back[0].first, B_Paste );
    BOOST_CHECK_EQUAL( back[0].second, pcbIUScale.mmToIU( -1.0 ) );
}


BOOST_AUTO_TEST_CASE( ConnectedFullCircleArcPreservesRingGeometry )
{
    constexpr uint32_t      subrecordSize = 57;
    constexpr size_t        recordSize = 1 + sizeof( subrecordSize ) + subrecordSize;
    std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );
    size_t                  offset = 0;

    auto append = [&]( auto aValue )
    {
        std::memcpy( content.get() + offset, &aValue, sizeof( aValue ) );
        offset += sizeof( aValue );
    };

    append( static_cast<uint8_t>( ALTIUM_RECORD::ARC ) );
    append( subrecordSize );
    append( static_cast<uint8_t>( ALTIUM_LAYER::TOP_LAYER ) );
    append( uint8_t{ 0 } );
    append( uint8_t{ 0 } );
    append( uint16_t{ 0 } );
    append( static_cast<uint16_t>( ALTIUM_POLYGON_NONE ) );
    append( static_cast<uint16_t>( ALTIUM_COMPONENT_NONE ) );
    append( uint32_t{ 0 } );
    append( int32_t{ 0 } );
    append( int32_t{ 0 } );
    append( uint32_t{ 100000 } );
    append( double{ 0.0 } );
    append( double{ 360.0 } );
    append( uint32_t{ 10000 } );
    append( uint16_t{ 0 } );
    append( uint8_t{ 0 } );
    append( uint32_t{ 0 } );
    append( static_cast<uint32_t>( ALTIUM_LAYER::UNKNOWN ) );
    append( uint8_t{ 0 } );

    BOOST_REQUIRE_EQUAL( offset, recordSize );

    ALTIUM_BINARY_PARSER  reader( content, recordSize );
    AARC6                 sourceArc( reader );
    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

    convertConnectedArc( importer, sourceArc, F_Cu );

    BOOST_REQUIRE_EQUAL( board.Tracks().size(), 2 );

    std::vector<const PCB_ARC*> arcs;

    for( const PCB_TRACK* track : board.Tracks() )
    {
        BOOST_REQUIRE_EQUAL( track->Type(), PCB_ARC_T );
        arcs.push_back( static_cast<const PCB_ARC*>( track ) );
    }

    for( const PCB_ARC* arc : arcs )
    {
        BOOST_CHECK_CLOSE( std::abs( arc->GetAngle().AsDegrees() ), 180.0, 1e-6 );
        BOOST_CHECK_CLOSE( arc->GetRadius(), pcbIUScale.mmToIU( 0.254 ), 1e-6 );
        BOOST_CHECK_EQUAL( arc->GetWidth(), pcbIUScale.mmToIU( 0.0254 ) );
        BOOST_CHECK_EQUAL( arc->GetLayer(), F_Cu );
    }

    BOOST_CHECK( arcs[0]->GetStart() == arcs[1]->GetEnd() );
    BOOST_CHECK( arcs[0]->GetEnd() == arcs[1]->GetStart() );
    BOOST_CHECK( board.Drawings().empty() );
}


/**
 * Altium keeps some arcs with a negative radius (a silkscreen circle split into two halves, in
 * one board met).  Read as unsigned, the radius became about 4.3 m and the arc was thrown far off
 * the board.  A negative radius puts each point on the far side of the centre, so it is the same
 * arc turned through half a circle.
 */
BOOST_AUTO_TEST_CASE( NegativeArcRadiusTurnsTheArc )
{
    auto parseArc = []( int32_t aRadius, double aStart, double aEnd )
    {
        constexpr uint32_t      subrecordSize = 57;
        constexpr size_t        recordSize = 1 + sizeof( subrecordSize ) + subrecordSize;
        std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );
        size_t                  offset = 0;

        auto append = [&]( auto aValue )
        {
            std::memcpy( content.get() + offset, &aValue, sizeof( aValue ) );
            offset += sizeof( aValue );
        };

        append( static_cast<uint8_t>( ALTIUM_RECORD::ARC ) );
        append( subrecordSize );
        append( static_cast<uint8_t>( ALTIUM_LAYER::TOP_OVERLAY ) );
        append( uint8_t{ 0 } );
        append( uint8_t{ 0 } );
        append( uint16_t{ 0 } );
        append( static_cast<uint16_t>( ALTIUM_POLYGON_NONE ) );
        append( static_cast<uint16_t>( ALTIUM_COMPONENT_NONE ) );
        append( uint32_t{ 0 } );
        append( int32_t{ 0 } );
        append( int32_t{ 0 } );
        append( aRadius );
        append( aStart );
        append( aEnd );
        append( uint32_t{ 78740 } );
        append( uint16_t{ 0 } );
        append( uint8_t{ 0 } );
        append( uint32_t{ 0 } );
        append( static_cast<uint32_t>( ALTIUM_LAYER::UNKNOWN ) );
        append( uint8_t{ 0 } );

        BOOST_REQUIRE_EQUAL( offset, recordSize );

        ALTIUM_BINARY_PARSER reader( content, recordSize );
        return AARC6( reader );
    };

    // 39370 units of 0.1 microinch are 0.1 mm
    AARC6 half = parseArc( -39370, 180.0, 360.0 );

    BOOST_CHECK_EQUAL( half.radius, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK_EQUAL( half.startangle, 0.0 );
    BOOST_CHECK_EQUAL( half.endangle, 180.0 );

    AARC6 quarter = parseArc( -39370, 0.0, 90.0 );

    BOOST_CHECK_EQUAL( quarter.startangle, 180.0 );
    BOOST_CHECK_EQUAL( quarter.endangle, 270.0 );

    // a full circle is the same circle
    AARC6 circle = parseArc( -39370, 0.0, 360.0 );

    BOOST_CHECK_EQUAL( circle.radius, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK_EQUAL( circle.startangle, 0.0 );
    BOOST_CHECK_EQUAL( circle.endangle, 360.0 );

    // and a positive radius is left alone
    AARC6 positive = parseArc( 39370, 0.0, 90.0 );

    BOOST_CHECK_EQUAL( positive.radius, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK_EQUAL( positive.startangle, 0.0 );
    BOOST_CHECK_EQUAL( positive.endangle, 90.0 );

    // the converted arc stays at its centre
    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

    convertConnectedArc( importer, half, F_Cu );

    for( const PCB_TRACK* track : board.Tracks() )
    {
        BOOST_REQUIRE_EQUAL( track->Type(), PCB_ARC_T );

        const PCB_ARC* arc = static_cast<const PCB_ARC*>( track );

        BOOST_CHECK_CLOSE( arc->GetRadius(), pcbIUScale.mmToIU( 0.1 ), 1e-6 );
        BOOST_CHECK_LE( std::abs( arc->GetStart().x ), pcbIUScale.mmToIU( 0.1 ) + 1 );
        BOOST_CHECK_LE( std::abs( arc->GetStart().y ), pcbIUScale.mmToIU( 0.1 ) + 1 );
    }
}


/**
 * Test basic board loading - verifies that the Altium import doesn't trigger any assertions
 * during the load process. This catches regressions in layer mapping and other import issues.
 */
BOOST_AUTO_TEST_CASE( BoardLoadNoAssertions )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc";

    // Load the board - should not trigger any assertions
    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    // Basic sanity checks
    BOOST_CHECK( board->GetNetCount() > 0 );
    BOOST_CHECK( board->Footprints().size() > 0 );
}


// A courtyard must be one closed outline, so stray open pieces cannot stay on the courtyard layer
BOOST_AUTO_TEST_CASE( CourtyardsAreClosed )
{
    int closed = 0;

    for( const char* name :
         { "HiFive/HiFive1.B01.PcbDoc", "eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc",
           "issue24456/Fastino_Ground_Isolator.PcbDoc", "issue25362/OpenRex_V1I1_PCB_reduced.PcbDoc" } )
    {
        std::unique_ptr<BOARD> board =
                m_altiumPlugin.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/" + name, nullptr );

        BOOST_REQUIRE( board );

        int open = 0;

        for( FOOTPRINT* footprint : board->Footprints() )
        {
            OUTLINE_ERROR_HANDLER onError = [&]( const wxString&, BOARD_ITEM*, BOARD_ITEM*, const VECTOR2I& )
            {
                open++;
            };

            footprint->BuildCourtyardCaches( &onError );

            closed += footprint->GetCourtyard( F_CrtYd ).OutlineCount();
            closed += footprint->GetCourtyard( B_CrtYd ).OutlineCount();
        }

        BOOST_TEST_CONTEXT( name )
        {
            BOOST_CHECK_EQUAL( open, 0 );
        }
    }

    // An outline moved off the layer would also report no error, so closed outlines must remain
    BOOST_CHECK_GT( closed, 0 );
}


// Imported zones keep Altium's stored fill, so their cached filled area must be computed at import
BOOST_AUTO_TEST_CASE( ImportedZonesReportFilledArea )
{
    int filledZones = 0;

    for( const char* name : { "HiFive/HiFive1.B01.PcbDoc", "eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc",
                              "zone_priorities/zone_priorities.PcbDoc", "issue24456/Fastino_Ground_Isolator.PcbDoc",
                              "issue25362/OpenRex_V1I1_PCB_reduced.PcbDoc" } )
    {
        std::unique_ptr<BOARD> board =
                m_altiumPlugin.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/" + name, nullptr );

        BOOST_REQUIRE( board );

        for( ZONE* zone : board->Zones() )
        {
            double recomputed = 0.0;

            for( PCB_LAYER_ID layer : zone->GetLayerSet() )
            {
                if( zone->HasFilledPolysForLayer( layer ) )
                    recomputed += zone->GetFilledPolysList( layer )->Area();
            }

            if( recomputed <= 0.0 )
                continue;

            filledZones++;

            BOOST_TEST_CONTEXT( name << " zone " << zone->m_Uuid.AsStdString() )
            {
                BOOST_CHECK_GT( zone->GetFilledArea(), 0.0 );
                BOOST_CHECK_CLOSE( zone->GetFilledArea(), recomputed, 0.01 );
            }
        }
    }

    BOOST_CHECK_GT( filledZones, 0 );
}


// Zones of one priority are poured in the order of their identifiers, which every import makes anew, so split planes
// that lie over one another need priorities of their own: the one inside above the one around it (#1258)
BOOST_AUTO_TEST_CASE( NestedSplitPlanesPourAlikeOnEveryImport )
{
    const std::string path =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc";

    auto pour = [&]()
    {
        PCB_IO_ALTIUM_DESIGNER plugin;
        std::unique_ptr<BOARD> board = plugin.LoadBoard( path, nullptr );
        BOOST_REQUIRE( board );
        board->BuildConnectivity();

        ZONE_FILLER filler( board.get(), nullptr );
        filler.Fill( plugin.GetZonesToFill() );

        std::map<wxString, std::pair<unsigned, double>> planes;

        for( ZONE* zone : board->Zones() )
        {
            if( zone->GetIsRuleArea() || zone->GetFirstLayer() != In2_Cu )
                continue;

            zone->CalculateFilledArea();
            planes[zone->GetNetname()] = { zone->GetAssignedPriority(), zone->GetFilledArea() };
        }

        return planes;
    };

    const auto first = pour();
    BOOST_REQUIRE_EQUAL( first.size(), 3 );

    // P1.8VA lies inside P1.8VD, and both inside P3.3V
    BOOST_CHECK_GT( first.at( wxS( "P1.8VA" ) ).first, first.at( wxS( "P1.8VD" ) ).first );
    BOOST_CHECK_GT( first.at( wxS( "P1.8VD" ) ).first, first.at( wxS( "P3.3V" ) ).first );

    // Left to the identifiers, each import takes either side, so eight agree once in a hundred runs
    for( int i = 0; i < 7; ++i )
        BOOST_REQUIRE( pour() == first );
}


// A board outline with jogs from rounding in the file must still build into one closed shape
BOOST_AUTO_TEST_CASE( OutlineBuilds )
{
    for( const char* name :
         { "HiFive/HiFive1.B01.PcbDoc", "eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc",
           "issue13750/altium2kicad_region_soldermask_expansion.PcbDoc", "issue24456/Fastino_Ground_Isolator.PcbDoc",
           "issue24654/PCB1.PcbDoc", "issue24847/PCB1.PcbDoc", "issue25362/OpenRex_V1I1_PCB_reduced.PcbDoc" } )
    {
        std::unique_ptr<BOARD> board =
                m_altiumPlugin.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/" + name, nullptr );

        BOOST_REQUIRE( board );

        int            errors = 0;
        SHAPE_POLY_SET outline;

        OUTLINE_ERROR_HANDLER onError = [&]( const wxString&, BOARD_ITEM*, BOARD_ITEM*, const VECTOR2I& )
        {
            errors++;
        };

        // An inferred outline would hide an import that lost the edge shapes
        const bool built = BuildBoardPolygonOutlines( board.get(), outline, pcbIUScale.mmToIU( 0.05 ),
                                                      board->GetOutlinesChainingEpsilon(), false, &onError );

        BOOST_TEST_CONTEXT( name )
        {
            BOOST_CHECK( built );
            BOOST_CHECK_GT( outline.OutlineCount(), 0 );
            BOOST_CHECK_EQUAL( errors, 0 );
        }
    }
}


// GetImportedCachedLibraryFootprints() is caller-owns, so Altium must clone rather than alias
// aliasing would let the reconciler (takes ownership) double-free the board
BOOST_AUTO_TEST_CASE( CachedLibraryFootprintsAreOwnedCopies )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/HiFive/HiFive1.B01.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );
    BOOST_REQUIRE_GT( board->Footprints().size(), 0 );

    std::vector<FOOTPRINT*> cached = m_altiumPlugin.GetImportedCachedLibraryFootprints();

    // adopt ownership so the clones free with the test
    std::vector<std::unique_ptr<FOOTPRINT>> owned;

    for( FOOTPRINT* fp : cached )
        owned.emplace_back( fp );

    BOOST_CHECK_EQUAL( cached.size(), board->Footprints().size() );

    std::set<FOOTPRINT*> boardFootprints( board->Footprints().begin(), board->Footprints().end() );

    // no returned footprint may alias a board-owned one
    for( FOOTPRINT* fp : cached )
    {
        BOOST_CHECK_MESSAGE( boardFootprints.count( fp ) == 0,
                             "GetImportedCachedLibraryFootprints returned a board-owned footprint" );
    }
}


/**
 * Altium emits metadata for all 16 legacy internal-plane slots even when most are absent from the
 * physical stackup.  Only active planes should be offered to the layer mapper; otherwise every
 * unused slot produces a misleading warning during command-line imports.
 */
BOOST_AUTO_TEST_CASE( UnusedInternalPlanesNotMapped )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc";

    std::set<wxString> mappedLayerNames;

    m_altiumPlugin.RegisterCallback(
            [&]( const std::vector<INPUT_LAYER_DESC>& aLayers )
            {
                for( const INPUT_LAYER_DESC& layer : aLayers )
                    mappedLayerNames.insert( layer.Name );

                return PCB_IO_ALTIUM_DESIGNER::DefaultLayerMappingCallback( aLayers );
            } );

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );
    BOOST_CHECK( mappedLayerNames.count( wxS( "Internal Plane 1" ) ) );
    BOOST_CHECK( mappedLayerNames.count( wxS( "Internal Plane 2" ) ) );

    for( int plane = 3; plane <= 16; ++plane )
    {
        wxString name = wxString::Format( wxS( "Internal Plane %d" ), plane );
        BOOST_CHECK_MESSAGE( !mappedLayerNames.count( name ),
                             wxString::Format( "Unused layer '%s' reached the mapper", name ) );
    }
}


/**
 * Altium leaves the keepout restriction mask empty when the layer already says what a primitive
 * does, so the mask has to be substituted from the layer.  An internal plane is negative and
 * anything drawn on it takes copper away; the Keep-Out layer keeps everything out.  eDP_adapter
 * carries both kinds and no explicit mask, so importing the raw zero produced rule areas which
 * restricted nothing.
 */
BOOST_AUTO_TEST_CASE( KeepoutRestrictionsImpliedByLayer )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    int planeSplits = 0;
    int keepOutLayer = 0;
    int inert = 0;

    for( const ZONE* zone : collectRuleAreas( *board ) )
    {
        const bool tracks = zone->GetDoNotAllowTracks();
        const bool vias = zone->GetDoNotAllowVias();
        const bool pads = zone->GetDoNotAllowPads();
        const bool fills = zone->GetDoNotAllowZoneFills();
        const bool footprints = zone->GetDoNotAllowFootprints();

        if( fills && !tracks && !vias && !pads && !footprints )
            planeSplits++;
        else if( fills && tracks && vias && pads && !footprints )
            keepOutLayer++;
        else if( !fills && !tracks && !vias && !pads && !footprints )
            inert++;
    }

    BOOST_CHECK_EQUAL( inert, 0 );
    BOOST_CHECK_EQUAL( planeSplits, 87 );
    BOOST_CHECK_EQUAL( keepOutLayer, 8 );
}


/**
 * A shape-based region stores its restriction mask under the property key KEEPOUTRESTRICTIONS.
 * The importer used to read a truncated spelling which never matched, so every keepout region
 * fell back to the all-restrictions default.  Fastino's regions carry 17, which is vias plus
 * through-hole pads; KiCad only has a combined pad restriction, so the through-hole bit alone
 * cannot be represented and vias are the only restriction that survives.
 */
BOOST_AUTO_TEST_CASE( ExplicitKeepoutRestrictionMaskIsRead )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    int viasOnly = 0;
    int everything = 0;

    for( const ZONE* zone : collectRuleAreas( *board ) )
    {
        const bool tracks = zone->GetDoNotAllowTracks();
        const bool vias = zone->GetDoNotAllowVias();
        const bool pads = zone->GetDoNotAllowPads();
        const bool fills = zone->GetDoNotAllowZoneFills();

        if( vias && !tracks && !pads && !fills )
            viasOnly++;
        else if( vias && tracks && pads && fills )
            everything++;
    }

    BOOST_CHECK_EQUAL( everything, 0 );
    BOOST_CHECK_EQUAL( viasOnly, 2 );
}


/**
 * Test that netclass pattern assignments result in direct netclass assignments on nets.
 * This is a regression test for https://gitlab.com/kicad/code/kicad/-/issues/15584
 *
 * Validates that when an Altium board with netclasses is imported, the nets are directly
 * assigned to their netclasses (not just through pattern resolution).
 */
BOOST_AUTO_TEST_CASE( NetclassAssignment )
{
    // HiFive1.B01.PcbDoc has Altium netclass definitions
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/HiFive/HiFive1.B01.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    // Get the net settings which contains pattern assignments
    std::shared_ptr<NET_SETTINGS> netSettings = board->GetDesignSettings().m_NetSettings;

    BOOST_REQUIRE( netSettings );

    // Check if there are any pattern assignments in the board
    auto& patternAssignments = netSettings->GetNetclassPatternAssignments();

    // The HiFive board should have netclass definitions - require this for the test to be meaningful
    BOOST_REQUIRE_MESSAGE( patternAssignments.size() > 0, "Test file must have netclass pattern assignments" );

    // For each net that has a pattern assignment, verify that the NETINFO_ITEM
    // has a netclass directly assigned (not just through pattern resolution)
    bool foundAssignedNet = false;

    for( NETINFO_ITEM* net : board->GetNetInfo() )
    {
        if( net->GetNetCode() <= 0 )
            continue;

        // Get the netclass directly from the NETINFO_ITEM
        NETCLASS* directNetclass = net->GetNetClass();

        // Get the effective netclass from pattern resolution
        std::shared_ptr<NETCLASS> effectiveNetclass = netSettings->GetEffectiveNetClass( net->GetNetname() );

        // If this net has a non-default effective netclass, the direct assignment
        // should also be non-default (this is what the fix ensures)
        if( effectiveNetclass && effectiveNetclass->GetName() != NETCLASS::Default )
        {
            BOOST_CHECK_MESSAGE(
                    directNetclass != nullptr,
                    wxString::Format( "Net '%s' should have a direct netclass assignment", net->GetNetname() ) );

            if( directNetclass )
            {
                foundAssignedNet = true;

                // The direct netclass should match what effective resolution returns
                // (or be part of the effective class for multi-netclass scenarios)
                BOOST_CHECK_MESSAGE( directNetclass->GetName() != NETCLASS::Default,
                                     wxString::Format( "Net '%s' should not have default netclass, "
                                                       "expected effective class or component",
                                                       net->GetNetname() ) );
            }
        }
    }

    // If there were pattern assignments, we should have found at least one assigned net
    BOOST_CHECK_MESSAGE( foundAssignedNet, "At least one net should have a non-default netclass assigned" );
}


/**
 * Altium nets can be nameless.  NETINFO_LIST keys nets by name and the unconnected net owns the
 * empty string, so the importer substitutes a placeholder.  That placeholder must not land on a
 * name the board already uses, or the two nets are merged.
 */
BOOST_AUTO_TEST_CASE( UnnamedNetPlaceholderAvoidsCollisions )
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    int                    counter = 0;

    wxString first = AltiumUnnamedNetName( *board, counter );
    BOOST_CHECK_EQUAL( first, wxT( "__ALTIUM_UNNAMED_NET_1" ) );

    board->Add( new NETINFO_ITEM( board.get(), first, -1 ), ADD_MODE::APPEND );
    board->Add( new NETINFO_ITEM( board.get(), wxT( "__ALTIUM_UNNAMED_NET_2" ), -1 ), ADD_MODE::APPEND );

    wxString second = AltiumUnnamedNetName( *board, counter );
    BOOST_CHECK_EQUAL( second, wxT( "__ALTIUM_UNNAMED_NET_3" ) );

    board->Add( new NETINFO_ITEM( board.get(), second, -1 ), ADD_MODE::APPEND );

    // Three distinct nets plus the unconnected net; a collision would have aliased one away
    BOOST_CHECK_EQUAL( board->GetNetInfo().GetNetCount(), 4 );
}


/**
 * Altium keeps its preferred track width, via size and clearance in design rules rather than in
 * the design settings.  Fastino_Ground_Isolator.PcbDoc carries an All/All Width rule of 11.811mil
 * and RoutingVias of 23.622mil/11.811mil, plus a Width rule of 13.7795mil scoped to the '50R'
 * netclass.
 */
BOOST_AUTO_TEST_CASE( RulesPopulateNetclasses )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    std::shared_ptr<NET_SETTINGS> netSettings = board->GetDesignSettings().m_NetSettings;
    std::shared_ptr<NETCLASS>     defaultNetclass = netSettings->GetDefaultNetclass();

    BOOST_CHECK_EQUAL( defaultNetclass->GetTrackWidth(), pcbIUScale.mmToIU( 0.3 ) );
    BOOST_CHECK_EQUAL( defaultNetclass->GetViaDiameter(), pcbIUScale.mmToIU( 0.6 ) );
    BOOST_CHECK_EQUAL( defaultNetclass->GetViaDrill(), pcbIUScale.mmToIU( 0.3 ) );

    auto it = netSettings->GetNetclasses().find( wxT( "50R" ) );

    BOOST_REQUIRE( it != netSettings->GetNetclasses().end() );
    BOOST_CHECK_EQUAL( it->second->GetTrackWidth(), pcbIUScale.mmToIU( 0.35 ) );

    BOOST_CHECK( board->m_LegacyDesignSettingsLoaded );
}


/**
 * An Altium design can keep a rule for a netclass it no longer defines, and the constraint is
 * then lost with nothing to show for it.  HiFive1.B01.PcbDoc carries a Width rule scoped to
 * InNetClass('PWR') but declares no such netclass, while Fastino_Ground_Isolator.PcbDoc resolves
 * every netclass its rules name and so must stay quiet.
 */
BOOST_AUTO_TEST_CASE( UnresolvedNetclassRulesAreReported )
{
    auto messagesFor = [this]( const std::string& aRelativePath )
    {
        KI_TEST::CAPTURING_REPORTER reporter;
        m_altiumPlugin.SetReporter( &reporter );

        std::unique_ptr<BOARD> board =
                m_altiumPlugin.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + aRelativePath, nullptr );
        m_altiumPlugin.SetReporter( nullptr );

        std::vector<wxString> hits;

        for( const KI_TEST::CAPTURING_REPORTER::MESSAGE& message : reporter.GetMessages() )
        {
            if( message.text.Contains( wxS( "does not define" ) ) )
                hits.push_back( message.text );
        }

        return hits;
    };

    std::vector<wxString> hiFive = messagesFor( "plugins/altium/HiFive/HiFive1.B01.PcbDoc" );

    BOOST_REQUIRE_EQUAL( hiFive.size(), 1 );
    BOOST_CHECK( hiFive[0].Contains( wxS( "'PWR'" ) ) );

    // A board whose rules all resolve must not be told anything
    BOOST_CHECK_EQUAL( messagesFor( "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc" ).size(), 0 );
}


/**
 * Altium allows several rules of one kind to target the same netclass and resolves them by
 * priority, where 1 is the most specific.  Disabled rules never apply, and a rule is only about
 * one netclass when its second scope is unrestricted.
 */
BOOST_AUTO_TEST_CASE( NetclassRulePriority )
{
    auto makeWidthRule = []( int aPriority, bool aEnabled, const wxString& aScope2, int aWidth )
    {
        ARULE6 rule;
        rule.kind = ALTIUM_RULE_KIND::WIDTH;
        rule.priority = aPriority;
        rule.enabled = aEnabled;
        rule.scope1expr = wxT( "InNetClass('SIG')" );
        rule.scope2expr = aScope2;
        rule.preferredWidth = aWidth;
        return rule;
    };

    BOARD                     board;
    NET_SETTINGS&             netSettings = *board.GetDesignSettings().m_NetSettings;
    std::shared_ptr<NETCLASS> sig = std::make_shared<NETCLASS>( wxT( "SIG" ), false );

    netSettings.SetNetclass( wxT( "SIG" ), sig );

    // Sorted by priority ascending, matching the order produced by ParseRules6Data
    std::map<ALTIUM_RULE_KIND, std::vector<ARULE6>> rules;
    rules[ALTIUM_RULE_KIND::WIDTH] = {
        makeWidthRule( 1, true, wxT( "All" ), 100 ),
        makeWidthRule( 2, true, wxT( "All" ), 200 ),
    };

    ApplyAltiumNetclassRules( rules, netSettings );
    BOOST_CHECK_EQUAL( sig->GetTrackWidth(), 100 );

    // A disabled priority 1 rule leaves the next one in charge
    sig->SetTrackWidth( std::optional<int>() );
    rules[ALTIUM_RULE_KIND::WIDTH][0].enabled = false;

    ApplyAltiumNetclassRules( rules, netSettings );
    BOOST_CHECK_EQUAL( sig->GetTrackWidth(), 200 );

    // A restricted second scope means the rule is not simply "this netclass"
    sig->SetTrackWidth( std::optional<int>() );
    rules[ALTIUM_RULE_KIND::WIDTH][1].scope2expr = wxT( "IsRegion" );

    ApplyAltiumNetclassRules( rules, netSettings );
    BOOST_CHECK( !sig->HasTrackWidth() );
}


/**
 * Verify that copper zones in imported Altium boards have non-zero local clearance values
 * derived from rules whose scope expressions match polygons.
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/18408
 */
static void checkAllCopperFillZonesHaveClearance( PCB_IO_ALTIUM_DESIGNER& aPlugin, const std::string& aRelativePath )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + aRelativePath;

    std::unique_ptr<BOARD> board = aPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    int fillZoneCount = 0;
    int fillZonesWithClearance = 0;

    for( ZONE* zone : board->Zones() )
    {
        if( !zone->IsOnCopperLayer() || zone->GetIsRuleArea() || zone->IsTeardropArea() )
            continue;

        fillZoneCount++;

        if( zone->GetLocalClearance().has_value() && zone->GetLocalClearance().value() > 0 )
            fillZonesWithClearance++;
    }

    BOOST_CHECK_GT( fillZoneCount, 0 );

    BOOST_CHECK_MESSAGE( fillZonesWithClearance == fillZoneCount,
                         wxString::Format( "%s: %d/%d copper fill zones have clearance set", aRelativePath,
                                           fillZonesWithClearance, fillZoneCount ) );
}


BOOST_AUTO_TEST_CASE( ZoneClearances_eDP )
{
    checkAllCopperFillZonesHaveClearance( m_altiumPlugin,
                                          "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc" );
}


BOOST_AUTO_TEST_CASE( ZoneClearances_HiFive )
{
    checkAllCopperFillZonesHaveClearance( m_altiumPlugin, "plugins/altium/HiFive/HiFive1.B01.PcbDoc" );
}


/**
 * Test altiumScopeExprMatchesPolygon utility function.
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/18408
 *
 * Validates that the scope expression matching correctly identifies polygon-related
 * Altium rule scope expressions used for zone clearance rules.
 */
BOOST_AUTO_TEST_CASE( ScopeExprMatchesPolygon )
{
    // Positive matches: expressions that reference polygons
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "InPolygon" ) ) );
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "InPoly" ) ) );
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "IsPolygon" ) ) );
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "IsPoly" ) ) );

    // Case insensitivity
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "inpolygon" ) ) );
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "INPOLYGON" ) ) );
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "inPOLY" ) ) );

    // Contained within longer expressions
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "InPolygon And InNet('GND')" ) ) );
    BOOST_CHECK( altiumScopeExprMatchesPolygon( wxT( "(InPoly) Or IsVia" ) ) );

    // Negative matches: expressions that don't reference polygons
    BOOST_CHECK( !altiumScopeExprMatchesPolygon( wxT( "All" ) ) );
    BOOST_CHECK( !altiumScopeExprMatchesPolygon( wxT( "IsVia" ) ) );
    BOOST_CHECK( !altiumScopeExprMatchesPolygon( wxT( "IsTrack" ) ) );
    BOOST_CHECK( !altiumScopeExprMatchesPolygon( wxT( "InNet('GND')" ) ) );
    BOOST_CHECK( !altiumScopeExprMatchesPolygon( wxT( "InComponent('U1')" ) ) );
    BOOST_CHECK( !altiumScopeExprMatchesPolygon( wxT( "" ) ) );
}


/**
 * Verify selectAltiumPolygonRule honours Altium priority order (1 = highest).
 * Regression guard for selecting a less-specific polygon rule when multiple
 * polygon-scoped rules exist alongside default (All/All) rules.
 */
BOOST_AUTO_TEST_CASE( SelectAltiumPolygonRule_PriorityOrder )
{
    auto makeRule = []( int aPriority, const wxString& aScope1, const wxString& aScope2, int aClearance )
    {
        ARULE6 rule;
        rule.priority = aPriority;
        rule.scope1expr = aScope1;
        rule.scope2expr = aScope2;
        rule.clearanceGap = aClearance;
        return rule;
    };

    // Sorted by priority ascending, matching the order produced by ParseRules6Data.
    std::vector<ARULE6> rules = {
        makeRule( 1, wxT( "InPolygon And InNet('GND')" ), wxT( "All" ), 100 ),
        makeRule( 2, wxT( "InPolygon" ), wxT( "All" ), 200 ),
        makeRule( 3, wxT( "All" ), wxT( "All" ), 300 ),
        makeRule( 4, wxT( "All" ), wxT( "All" ), 400 ),
    };

    const ARULE6* selected = selectAltiumPolygonRule( rules );
    BOOST_REQUIRE( selected != nullptr );
    BOOST_CHECK_EQUAL( selected->priority, 1 );
    BOOST_CHECK_EQUAL( selected->clearanceGap, 100 );

    rules.erase( rules.begin() );
    selected = selectAltiumPolygonRule( rules );
    BOOST_REQUIRE( selected != nullptr );
    BOOST_CHECK_EQUAL( selected->priority, 2 );
    BOOST_CHECK_EQUAL( selected->clearanceGap, 200 );

    rules.erase( rules.begin() );
    BOOST_CHECK( selectAltiumPolygonRule( rules ) == nullptr );

    BOOST_CHECK( selectAltiumPolygonRule( {} ) == nullptr );

    // A rule Altium ignores must not beat the one it actually applies
    rules = {
        makeRule( 1, wxT( "InPolygon And InNet('GND')" ), wxT( "All" ), 100 ),
        makeRule( 2, wxT( "InPolygon" ), wxT( "All" ), 200 ),
    };
    rules[0].enabled = false;

    selected = selectAltiumPolygonRule( rules );
    BOOST_REQUIRE( selected != nullptr );
    BOOST_CHECK_EQUAL( selected->clearanceGap, 200 );
}


/**
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24458
 *
 * The Fastino board references every via's solder mask expansion from the hole edge.  KiCad vias
 * cannot represent a hole-referenced opening, so when the resulting opening does not clear the via
 * land the importer must tent the side instead of leaving the copper exposed.  Before the fix these
 * vias were imported untented, so verify the imported board tents both sides of every via.
 *
 * This is the same board used by the issue 24456 stackup test.
 */
BOOST_AUTO_TEST_CASE( Via_HoleReferencedMaskTenting )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    int viaCount = 0;
    int frontExposed = 0;
    int backExposed = 0;

    for( PCB_TRACK* track : board->Tracks() )
    {
        if( track->Type() != PCB_VIA_T )
            continue;

        const PCB_VIA* via = static_cast<const PCB_VIA*>( track );
        viaCount++;

        if( via->GetFrontTentingMode() != TENTING_MODE::TENTED )
            frontExposed++;

        if( via->GetBackTentingMode() != TENTING_MODE::TENTED )
            backExposed++;
    }

    BOOST_REQUIRE_GT( viaCount, 0 );

    // Every via on this board carries a hole-referenced mask opening narrower than its land, so the
    // importer must tent both sides of all of them.
    BOOST_CHECK_MESSAGE( frontExposed == 0, wxString::Format( "%d of %d vias left front-exposed despite a "
                                                              "hole-referenced mask",
                                                              frontExposed, viaCount ) );
    BOOST_CHECK_MESSAGE( backExposed == 0, wxString::Format( "%d of %d vias left back-exposed despite a "
                                                             "hole-referenced mask",
                                                             backExposed, viaCount ) );

    // Guard the tenting heuristic's boundary cases directly.  A wide hole-referenced opening that
    // clears the land must NOT tent, a land-referenced via must NOT be silently tented, and an
    // explicit Altium tent flag must always tent regardless of expansion mode.
    const uint32_t holeSize = 300000;  // 0.3mm
    const int      landWidth = 600000; // 0.6mm

    BOOST_CHECK( !altiumViaSideIsTented( /*tentFlag*/ false, /*manual*/ true, /*fromHole*/ true, holeSize,
                                         /*expansion*/ 500000, landWidth ) );
    BOOST_CHECK( !altiumViaSideIsTented( /*tentFlag*/ false, /*manual*/ true, /*fromHole*/ false, holeSize,
                                         /*expansion*/ 30000, landWidth ) );
    BOOST_CHECK( altiumViaSideIsTented( /*tentFlag*/ true, /*manual*/ false, /*fromHole*/ false, holeSize,
                                        /*expansion*/ 0, landWidth ) );

    // A narrow hole-referenced opening (hole + 2 * expansion <= land) tents the side.
    BOOST_CHECK( altiumViaSideIsTented( /*tentFlag*/ false, /*manual*/ true, /*fromHole*/ true, holeSize,
                                        /*expansion*/ 30000, landWidth ) );
}


BOOST_AUTO_TEST_CASE( SlotDrillDimensionsSurviveUnsupportedRotation )
{
    bool rotationSupported;

    BOOST_CHECK_EQUAL( altiumSlotDrillSize( 550000, 850000, 0.0, rotationSupported ), VECTOR2I( 850000, 550000 ) );
    BOOST_CHECK( rotationSupported );

    BOOST_CHECK_EQUAL( altiumSlotDrillSize( 550000, 850000, 90.0, rotationSupported ), VECTOR2I( 550000, 850000 ) );
    BOOST_CHECK( rotationSupported );

    BOOST_CHECK_EQUAL( altiumSlotDrillSize( 550000, 850000, 45.0, rotationSupported ), VECTOR2I( 850000, 550000 ) );
    BOOST_CHECK( !rotationSupported );
}


/**
 * Verify that the dielectric loss tangent is imported from the modern Altium physical stackup
 * (LAYER_V8_/V9_STACK_LAYER keys). The legacy LAYER<n> records used to build the stackup do not
 * carry the loss tangent, so it must be backfilled from the modern keys.
 *
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24456
 */
BOOST_AUTO_TEST_CASE( StackupDielectricLossTangent )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    const BOARD_DESIGN_SETTINGS& designSettings = board->GetDesignSettings();
    const BOARD_STACKUP&         stackup = designSettings.GetStackupDescriptor();

    BOOST_REQUIRE( designSettings.m_HasStackup );
    BOOST_CHECK( board->GetStackupOrDefault() == stackup );

    int dielectricCount = 0;
    int dielectricWithTangent = 0;

    for( const BOARD_STACKUP_ITEM* item : stackup.GetList() )
    {
        if( item->GetType() != BS_ITEM_TYPE_DIELECTRIC )
            continue;

        for( int sub = 0; sub < item->GetSublayersCount(); sub++ )
        {
            // Only count dielectric sublayers that carry a real dielectric (non-zero thickness)
            if( item->GetThickness( sub ) <= 0 )
                continue;

            dielectricCount++;

            double tangent = item->GetLossTangent( sub );

            if( tangent > 0. )
            {
                dielectricWithTangent++;

                // Every prepreg/core dielectric in this board uses a 0.020 loss tangent.
                BOOST_CHECK_CLOSE( tangent, 0.020, 1e-6 );
            }
        }
    }

    BOOST_REQUIRE_GT( dielectricCount, 0 );

    // All of the board's substantive dielectrics carry a loss tangent in the Altium source, so
    // every imported dielectric sublayer must receive it.
    BOOST_CHECK_MESSAGE( dielectricWithTangent == dielectricCount,
                         wxString::Format( "Only %d of %d dielectric sublayers received a loss "
                                           "tangent from the Altium stackup",
                                           dielectricWithTangent, dielectricCount ) );
}


/**
 * Test that Altium project parameters (special strings) are imported as KiCad project text
 * variables so that board text such as ".PCB_Revision" resolves to its value.
 *
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24455
 */
BOOST_AUTO_TEST_CASE( ProjectParametersToTextVars )
{
    std::string dataDir = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/";
    std::string pcbDoc = dataDir + "Fastino_Ground_Isolator.PcbDoc";
    std::string prjPcb = dataDir + "Fastino_Ground_Isolator.PrjPcb";

    SETTINGS_MANAGER settingsManager;
    settingsManager.LoadProject( "" );
    PROJECT& project = settingsManager.Prj();

    std::map<std::string, UTF8> props;
    props["project_file"] = prjPcb;

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( pcbDoc, &props, &project );

    const std::map<wxString, wxString>& textVars = project.GetTextVars();

    // The parameter that the issue reports as broken must resolve to its value.
    BOOST_REQUIRE( textVars.count( wxS( "PCB_REVISION" ) ) );
    BOOST_CHECK_EQUAL( textVars.at( wxS( "PCB_REVISION" ) ), wxS( "A" ) );

    // A representative sample of the remaining project parameters must all be present.
    BOOST_CHECK_EQUAL( textVars.at( wxS( "COMPANY_NAME" ) ), wxS( "ETH Zurich" ) );
    BOOST_CHECK_EQUAL( textVars.at( wxS( "PROJECT_NAME" ) ), wxS( "Fastino Ground Isolator" ) );
    BOOST_CHECK_EQUAL( textVars.at( wxS( "REVISION_MAJOR" ) ), wxS( "1" ) );
    BOOST_CHECK_EQUAL( textVars.at( wxS( "YEAR" ) ), wxS( "2026" ) );

    // Board text referencing the special string now resolves through the project variable.
    wxString resolved = ExpandTextVars( wxS( "${PCB_REVISION}" ), &project, INTERNAL );
    BOOST_CHECK_EQUAL( resolved, wxS( "A" ) );

    // End-to-end: an actual imported board text that references ${PCB_REVISION} must render its
    // value once the board is linked to the project carrying the variable. This guards against a
    // regression in the Altium special-string conversion as well as the variable registration.
    board->SetProject( &project, true /* reference only */ );

    bool sawResolvedBoardText = false;

    for( BOARD_ITEM* item : board->Drawings() )
    {
        const EDA_TEXT* text = dynamic_cast<const EDA_TEXT*>( item );

        if( text && text->GetText().Contains( wxS( "${PCB_REVISION}" ) ) )
        {
            wxString shown = text->GetShownText( INTERNAL );
            BOOST_CHECK( !shown.Contains( wxS( "${PCB_REVISION}" ) ) );
            BOOST_CHECK( shown.Contains( wxS( "A" ) ) );
            sawResolvedBoardText = true;
        }
    }

    BOOST_CHECK( sawResolvedBoardText );
}


/**
 * Test that importing project parameters does not overwrite text variables that already exist
 * on the project, and that names reserved for KiCad's contextual resolution are not imported.
 */
BOOST_AUTO_TEST_CASE( ProjectParametersPreserveExisting )
{
    std::string dataDir = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/";
    std::string pcbDoc = dataDir + "Fastino_Ground_Isolator.PcbDoc";
    std::string prjPcb = dataDir + "Fastino_Ground_Isolator.PrjPcb";

    SETTINGS_MANAGER settingsManager;
    settingsManager.LoadProject( "" );
    PROJECT& project = settingsManager.Prj();
    project.GetTextVars()[wxS( "PCB_REVISION" )] = wxS( "user-set" );

    std::map<std::string, UTF8> props;
    props["project_file"] = prjPcb;

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( pcbDoc, &props, &project );

    // A pre-existing variable wins over the imported parameter.
    BOOST_CHECK_EQUAL( project.GetTextVars().at( wxS( "PCB_REVISION" ) ), wxS( "user-set" ) );

    // Other parameters are still imported.
    BOOST_CHECK_EQUAL( project.GetTextVars().at( wxS( "COMPANY_NAME" ) ), wxS( "ETH Zurich" ) );
}


/**
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/25058
 *
 * Altium can only invert (knock out) TrueType strings, so the parser discards the inverted flag on
 * every other font type.  That guard was reversed, and so threw the flag away for exactly the
 * TrueType strings it exists to keep.  The HiFive board carries three inverted "GND" TrueType
 * strings on the top overlay.
 */
BOOST_AUTO_TEST_CASE( InvertedTrueTypeTextImportsAsKnockout )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/HiFive/HiFive1.B01.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );
    BOOST_REQUIRE( board );

    std::vector<PCB_TEXT*> knockouts;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        for( BOARD_ITEM* item : footprint->GraphicalItems() )
        {
            if( item->Type() == PCB_TEXT_T && item->IsKnockout() )
                knockouts.push_back( static_cast<PCB_TEXT*>( item ) );
        }
    }

    BOOST_REQUIRE_EQUAL( knockouts.size(), 3 );

    for( PCB_TEXT* text : knockouts )
        BOOST_CHECK_EQUAL( text->GetText(), wxString( wxT( "GND" ) ) );
}


// A free string justified to its center or its right end stands there by the box Altium stored for it, as Altium drew
// the string. The glyphs KiCad draws of another font, or of the string before its variables are replaced, are not
// those, and a string placed by their width lands off to one side
BOOST_AUTO_TEST_CASE( JustifiedFreeStringStandsByAltiumsBox )
{
    constexpr uint32_t      subrecordSize = 40;
    constexpr size_t        recordSize = 1 + sizeof( subrecordSize ) + subrecordSize;
    std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );
    std::memset( content.get(), 0, recordSize );
    content[0] = static_cast<char>( ALTIUM_RECORD::TEXT );
    std::memcpy( content.get() + 1, &subrecordSize, sizeof( subrecordSize ) );

    ALTIUM_BINARY_PARSER         reader( content, recordSize );
    std::map<uint32_t, wxString> stringTable;
    ATEXT6                       element( reader, stringTable );

    element.height = pcbIUScale.mmToIU( 1.0 );
    element.strokewidth = pcbIUScale.mmToIU( 0.1 );
    element.position = VECTOR2I( pcbIUScale.mmToIU( 100.0 ), pcbIUScale.mmToIU( 50.0 ) );
    element.textbox_rect_width = pcbIUScale.mmToIU( 7.0 );
    element.isJustificationValid = true;

    struct PLACEMENT
    {
        ALTIUM_TEXT_POSITION justification;
        bool                 isMirrored;
        double               expectedMm; ///< from the position along the string, to the anchor
    };

    // A TrueType string's box is the width of the string. A stroke one's is wider by the stroke on both sides, and only
    // strings of several lines are placed by justification
    struct FONT_CASE
    {
        const wxChar*    text;
        ALTIUM_TEXT_TYPE font;
        double           widthMm;
    };

    for( const FONT_CASE& font : { FONT_CASE{ wxT( "REF**" ), ALTIUM_TEXT_TYPE::TRUETYPE, 7.0 },
                                   FONT_CASE{ wxT( "TWO\nLINES" ), ALTIUM_TEXT_TYPE::STROKE, 6.8 } } )
    {
        element.text = font.text;
        element.fonttype = font.font;
        element.fontname = wxS( "Arial" );

        const PLACEMENT placements[] = {
            { ALTIUM_TEXT_POSITION::CENTER_BOTTOM, false, font.widthMm / 2 },
            { ALTIUM_TEXT_POSITION::RIGHT_BOTTOM, false, font.widthMm },
            { ALTIUM_TEXT_POSITION::CENTER_CENTER, true, -font.widthMm / 2 },
        };

        for( const PLACEMENT& placement : placements )
        {
            BOOST_TEST_CONTEXT( std::string( font.text == wxString( wxT( "REF**" ) ) ? "TrueType" : "stroke" )
                                << ", justification " << static_cast<int>( placement.justification ) )
            {
                element.textbox_rect_justification = placement.justification;
                element.isMirrored = placement.isMirrored;

                BOARD                 board;
                LAYER_MAPPING_HANDLER layerMappingHandler;
                ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );
                FOOTPRINT             footprint( &board );

                convertFootprintText( importer, footprint, element );

                BOOST_REQUIRE_EQUAL( footprint.GraphicalItems().size(), 1 );
                BOOST_REQUIRE_EQUAL( footprint.GraphicalItems().front()->Type(), PCB_TEXT_T );

                PCB_TEXT* text = static_cast<PCB_TEXT*>( footprint.GraphicalItems().front() );

                BOOST_CHECK_LE( std::abs( text->GetTextPos().x - element.position.x
                                          - pcbIUScale.mmToIU( placement.expectedMm ) ),
                                10 );
            }
        }
    }
}


// A TrueType height is the cell of Windows' metrics of its font (#1393), 1.195 em for the house's Monaspace Xenon. A
// font which is not here has none to read: its texts are sized by assumption, which is said once
BOOST_AUTO_TEST_CASE( TrueTypeSizesComeFromTheFontOrAreSaidToBeAssumed )
{
    constexpr uint32_t      subrecordSize = 40;
    constexpr size_t        recordSize = 1 + sizeof( subrecordSize ) + subrecordSize;
    std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );
    std::memset( content.get(), 0, recordSize );
    content[0] = static_cast<char>( ALTIUM_RECORD::TEXT );
    std::memcpy( content.get() + 1, &subrecordSize, sizeof( subrecordSize ) );

    ALTIUM_BINARY_PARSER         reader( content, recordSize );
    std::map<uint32_t, wxString> stringTable;
    ATEXT6                       element( reader, stringTable );

    element.text = wxS( "SIZED" );
    element.fonttype = ALTIUM_TEXT_TYPE::TRUETYPE;
    element.fontname = wxS( "Monaspace Xenon" );
    element.height = pcbIUScale.mmToIU( 3.346 );

    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    WX_STRING_REPORTER    reporter;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler, &reporter );
    FOOTPRINT             footprint( &board );

    convertFootprintText( importer, footprint, element );

    BOOST_REQUIRE_EQUAL( footprint.GraphicalItems().size(), 1 );
    const PCB_TEXT* text = static_cast<const PCB_TEXT*>( footprint.GraphicalItems().front() );
    BOOST_CHECK_EQUAL( text->GetTextSize().y, pcbIUScale.mmToIU( 2.0 ) );
    BOOST_CHECK( reporter.GetMessages().IsEmpty() );

    element.fontname = wxS( "No Such Font Anywhere" );
    convertFootprintText( importer, footprint, element );
    convertFootprintText( importer, footprint, element );

    const wxString messages = reporter.GetMessages();
    const size_t   first = messages.find( element.fontname );
    BOOST_REQUIRE( first != wxString::npos );
    BOOST_CHECK( messages.find( element.fontname, first + 1 ) == wxString::npos );
}


// A frame stands on its position, its lower left corner before it is turned about it, at the angle of its record,
// whatever the angle of its footprint. It used to be swung by the footprint's angle as well
BOOST_AUTO_TEST_CASE( FramedTextStaysInPlaceInATurnedFootprint )
{
    constexpr uint32_t      subrecordSize = 40;
    constexpr size_t        recordSize = 1 + sizeof( subrecordSize ) + subrecordSize;
    std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );
    std::memset( content.get(), 0, recordSize );
    content[0] = static_cast<char>( ALTIUM_RECORD::TEXT );
    std::memcpy( content.get() + 1, &subrecordSize, sizeof( subrecordSize ) );

    ALTIUM_BINARY_PARSER         reader( content, recordSize );
    std::map<uint32_t, wxString> stringTable;
    ATEXT6                       element( reader, stringTable );

    element.text = wxS( "FRAMED" );
    element.fonttype = ALTIUM_TEXT_TYPE::STROKE;
    element.height = pcbIUScale.mmToIU( 1.0 );
    element.strokewidth = pcbIUScale.mmToIU( 0.15 );
    element.isFrame = true;
    element.textbox_rect_width = pcbIUScale.mmToIU( 10.0 );
    element.textbox_rect_height = pcbIUScale.mmToIU( 2.0 );
    element.position = VECTOR2I( pcbIUScale.mmToIU( 100.0 ), pcbIUScale.mmToIU( 50.0 ) );

    for( const double footprintAngle : { 0.0, 90.0, 180.0, 270.0 } )
    {
        for( const double textAngle : { 0.0, 90.0, 180.0 } )
        {
            BOOST_TEST_CONTEXT( "footprint " << footprintAngle << ", text " << textAngle )
            {
                element.rotation = textAngle;

                BOARD                 board;
                LAYER_MAPPING_HANDLER layerMappingHandler;
                ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

                FOOTPRINT footprint( &board );
                footprint.SetPosition( VECTOR2I( pcbIUScale.mmToIU( 90.0 ), pcbIUScale.mmToIU( 60.0 ) ) );
                footprint.SetOrientationDegrees( footprintAngle );

                convertFootprintText( importer, footprint, element );

                BOOST_REQUIRE_EQUAL( footprint.GraphicalItems().size(), 1 );
                BOOST_REQUIRE_EQUAL( footprint.GraphicalItems().front()->Type(), PCB_TEXTBOX_T );

                PCB_TEXTBOX* frame = static_cast<PCB_TEXTBOX*>( footprint.GraphicalItems().front() );

                // The centre of the frame, from its corner: half its width along, half its height up
                VECTOR2I centre( element.textbox_rect_width / 2, -static_cast<int>( element.textbox_rect_height ) / 2 );
                RotatePoint( centre, EDA_ANGLE( textAngle, DEGREES_T ) );
                centre += element.position;

                const VECTOR2I read = ( frame->GetStart() + frame->GetEnd() ) / 2;

                BOOST_CHECK_LE( std::abs( read.x - centre.x ), 10 );
                BOOST_CHECK_LE( std::abs( read.y - centre.y ), 10 );
                BOOST_CHECK_EQUAL( frame->GetDrawRotation().Normalize().AsDegrees(), textAngle );
            }
        }
    }
}


/**
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24504
 *
 * The Fastino board places several labels as a coincident pair of free strings, one on a copper
 * layer and one on the matching soldermask layer.  Altium auto-sizes each string's bounding box
 * from its own rasterizer and may store a different box width (and stroke width) for the two
 * copies, so anchoring the imported KiCad text to that per-record box width pushed the copper and
 * mask copies apart.  Verify that every copper-layer free string that has a matching soldermask
 * free string (same text, mirroring and rotation) is imported with its ink centred on the same
 * point.
 */
BOOST_AUTO_TEST_CASE( CopperAndMaskTextCoincide )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );
    BOOST_REQUIRE( board );

    std::vector<PCB_TEXT*> copperTexts;
    std::vector<PCB_TEXT*> maskTexts;

    for( BOARD_ITEM* item : board->Drawings() )
    {
        if( item->Type() != PCB_TEXT_T )
            continue;

        PCB_TEXT*    text = static_cast<PCB_TEXT*>( item );
        PCB_LAYER_ID layer = text->GetLayer();

        if( IsCopperLayer( layer ) )
            copperTexts.push_back( text );
        else if( layer == F_Mask || layer == B_Mask )
            maskTexts.push_back( text );
    }

    BOOST_REQUIRE_MESSAGE( !copperTexts.empty(), "Board must contain copper-layer text" );
    BOOST_REQUIRE_MESSAGE( !maskTexts.empty(), "Board must contain soldermask-layer text" );

    // A copper string and a mask string are the same logical label when they share text, rotation
    // and mirroring.  Before the fix the gap was 50000-75000 IU (0.05-0.075 mm).

    int matchedPairs = 0;

    for( PCB_TEXT* copper : copperTexts )
    {
        for( PCB_TEXT* mask : maskTexts )
        {
            if( copper->GetText() != mask->GetText() || copper->GetTextAngle() != mask->GetTextAngle()
                || copper->IsMirrored() != mask->IsMirrored() )
            {
                continue;
            }

            // Only treat them as the same label when they are already near each other; distinct
            // labels that happen to share a glyph (e.g. several "+" pads) must not be cross-matched.
            VECTOR2I delta = copper->GetTextPos() - mask->GetTextPos();

            if( std::abs( delta.x ) > 500000 || std::abs( delta.y ) > 500000 )
                continue;

            matchedPairs++;

            // The copies' strokes differ, so their inks differ in width and their anchors with
            // them; what Altium keeps common, and so must the import, is the centre of the ink.
            // KiCad's stroke glyphs do not grow quite evenly with the pen, so within 20 microns.
            const int inkTolerance = 20000;

            VECTOR2I inkDelta =
                    copper->GetEffectiveTextShape()->BBox().Centre() - mask->GetEffectiveTextShape()->BBox().Centre();

            BOOST_CHECK_MESSAGE( std::abs( inkDelta.x ) <= inkTolerance && std::abs( inkDelta.y ) <= inkTolerance,
                                 wxString::Format( "Copper/mask copies of '%s' diverge by (%d, %d) IU",
                                                   copper->GetText(), inkDelta.x, inkDelta.y ) );
        }
    }

    BOOST_CHECK_MESSAGE( matchedPairs > 0, "Expected at least one coincident copper/soldermask text pair" );
}


/**
 * Altium draws its serif stroke font with glyph advances of its own, which the importer takes from
 * a table fitted to the text boxes Altium stores, since a text has no stored box of its own once
 * Altium has re-flowed it.  Serif text had no table, so it was placed with KiCad's wider glyph
 * widths and only its start was on Altium's ink.  The ink lengths below were measured on Altium's
 * own Gerbers (centre lines plus the stroke, a 0.2 mm stroke at a 1.2 mm height); the imported
 * centre lines must run as far as the Gerber's, within 60 microns.
 */
BOOST_AUTO_TEST_CASE( SerifStrokeTextRunsAsLongAsAltiumInk )
{
    struct SERIF_CASE
    {
        const wxChar* text;
        double        gerberInkMm;
    };

    const SERIF_CASE cases[] = {
        { wxT( "R12" ), 2.902 }, { wxT( "C10" ), 2.748 }, { wxT( "RV1" ), 3.079 }, { wxT( "D1" ), 1.845 }
    };

    constexpr uint32_t      subrecordSize = 40;
    constexpr size_t        recordSize = 1 + sizeof( subrecordSize ) + subrecordSize;
    std::unique_ptr<char[]> content = std::make_unique<char[]>( recordSize );
    std::memset( content.get(), 0, recordSize );
    content[0] = static_cast<char>( ALTIUM_RECORD::TEXT );
    std::memcpy( content.get() + 1, &subrecordSize, sizeof( subrecordSize ) );

    ALTIUM_BINARY_PARSER         reader( content, recordSize );
    std::map<uint32_t, wxString> stringTable;
    ATEXT6                       element( reader, stringTable );

    element.height = pcbIUScale.mmToIU( 1.2 );
    element.strokewidth = pcbIUScale.mmToIU( 0.2 );
    element.strokefonttype = ATEXT6::STROKE_FONT_TYPE::SERIF;
    element.fonttype = ALTIUM_TEXT_TYPE::STROKE;
    element.textbox_rect_width = 0;
    element.rotation = 0.0;

    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

    for( const SERIF_CASE& testCase : cases )
    {
        element.text = testCase.text;

        PCB_TEXT text( &board );
        text.SetText( element.text );

        BOOST_REQUIRE( placeStrokeText( importer, element, &text ) );

        const BOX2I  run = text.GetEffectiveTextShape()->BBox();
        const double centreLinesMm = pcbIUScale.IUTomm( run.GetWidth() - text.GetEffectiveTextPenWidth() );

        BOOST_CHECK_MESSAGE( std::abs( centreLinesMm - ( testCase.gerberInkMm - 0.2 ) ) < 0.06,
                             wxString::Format( "Serif '%s' runs %.3f mm, Altium's ink %.3f mm", element.text,
                                               centreLinesMm, testCase.gerberInkMm - 0.2 ) );
    }
}


/**
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24654
 *
 * Altium stores interactive length-tuning meanders as committed tracks and arcs plus a parametric
 * definition in the SmartUnions stream, referenced from each primitive by a union index.  The
 * importer used to drop the SmartUnions stream, so a converted board kept the tuned copper but lost
 * the editable length-tuning tool.  Verify that the Coil sample rebuilds its eight tuning patterns
 * (four single-track, four differential-pair) as PCB_TUNING_PATTERN generators wrapping the
 * imported copper.
 */
BOOST_AUTO_TEST_CASE( LengthTuningPatterns )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24654/PCB1.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    int tuningCount = 0;
    int singleCount = 0;
    int diffPairCount = 0;

    std::set<wxString> patternNames;

    for( PCB_GENERATOR* generator : board->Generators() )
    {
        PCB_TUNING_PATTERN* pattern = dynamic_cast<PCB_TUNING_PATTERN*>( generator );

        if( !pattern )
            continue;

        tuningCount++;
        patternNames.insert( pattern->GetName() );

        // Each pattern must wrap the real imported copper and carry Altium's meander parameters.
        BOOST_CHECK_MESSAGE( !pattern->GetBoardItems().empty(), "Imported tuning pattern wraps no copper" );
        BOOST_CHECK_GT( pattern->GetMaxAmplitude(), 0 );
        BOOST_CHECK_GT( pattern->GetSpacing(), 0 );

        // The members must be copper tracks/arcs that the importer placed on the board.
        std::set<int> memberNets;

        for( BOARD_ITEM* item : pattern->GetBoardItems() )
        {
            BOOST_CHECK( item->Type() == PCB_TRACE_T || item->Type() == PCB_ARC_T );
            BOOST_CHECK( item->GetParentGroup() == pattern );

            if( BOARD_CONNECTED_ITEM* bci = dynamic_cast<BOARD_CONNECTED_ITEM*>( item ) )
                memberNets.insert( bci->GetNetCode() );
        }

        if( pattern->GetTuningMode() == DIFF_PAIR )
        {
            diffPairCount++;

            // A differential-pair meander must keep both nets; collapsing them to one would
            // corrupt half the routing.
            BOOST_CHECK_EQUAL( memberNets.size(), 2 );
        }
        else if( pattern->GetTuningMode() == SINGLE )
        {
            singleCount++;
            BOOST_CHECK_EQUAL( memberNets.size(), 1 );
        }
    }

    BOOST_CHECK_EQUAL( tuningCount, 8 );
    BOOST_CHECK_EQUAL( singleCount, 4 );
    BOOST_CHECK_EQUAL( diffPairCount, 4 );

    // Each meander keeps the interactive union name Altium assigned it (from the UnionNames stream).
    const std::set<wxString> expectedNames = {
        wxT( "Interactive Length Tunings" ),
        wxT( "Interactive Length Tunings 1" ),
        wxT( "Interactive Length Tunings 2" ),
        wxT( "Interactive Length Tunings 3" ),
        wxT( "Interactive Diffpair Length Tunings" ),
        wxT( "Interactive Diffpair Length Tunings 1" ),
        wxT( "Interactive Diffpair Length Tunings 2" ),
        wxT( "Interactive Diffpair Length Tunings 3" ),
    };

    BOOST_CHECK( patternNames == expectedNames );
}


/**
 * Follow-up to https://gitlab.com/kicad/code/kicad/-/issues/24654
 *
 * A generator's members are never selectable in their own right, so the tuning pattern itself has to
 * be hittable.  Its outline -- and with it the bounding box and the point hit test -- is derived
 * entirely from the baseline, which the importer left empty: the imported meanders became
 * unselectable and un-editable.  Altium keeps the un-meandered route in the SmartUnions LINE/
 * LINEOTHER properties, so verify every imported pattern carries it and can be picked on it.
 */
BOOST_AUTO_TEST_CASE( LengthTuningPatternsAreSelectable )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24654/PCB1.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    int checked = 0;

    for( PCB_GENERATOR* generator : board->Generators() )
    {
        PCB_TUNING_PATTERN* pattern = dynamic_cast<PCB_TUNING_PATTERN*>( generator );

        if( !pattern )
            continue;

        checked++;

        BOOST_REQUIRE_MESSAGE( pattern->GetBaseLine().has_value(), "Imported tuning pattern has no baseline" );
        BOOST_REQUIRE_GT( pattern->GetBaseLine()->PointCount(), 1 );

        const SHAPE_LINE_CHAIN& baseLine = *pattern->GetBaseLine();

        // Editing snaps the origin onto copper, so the endpoints have to be the baseline's own
        BOOST_CHECK( pattern->GetPosition() == baseLine.CPoint( 0 ) );
        BOOST_CHECK( pattern->GetEnd() == baseLine.CLastPoint() );

        if( pattern->GetTuningMode() == DIFF_PAIR )
        {
            BOOST_REQUIRE_MESSAGE( pattern->GetBaseLineCoupled().has_value(),
                                   "Imported diff-pair tuning pattern has no coupled baseline" );
            BOOST_CHECK_GT( pattern->GetBaseLineCoupled()->PointCount(), 1 );
            BOOST_CHECK_GT( pattern->GetDiffPairGap(), 0 );
        }

        BOOST_CHECK_MESSAGE( !pattern->GetLastNetName().IsEmpty(),
                             "Imported tuning pattern is not attributed to a net" );

        // Clicking anywhere along the meander has to land on the generator
        for( int i = 0; i < baseLine.PointCount(); ++i )
        {
            BOOST_CHECK_MESSAGE( pattern->HitTest( baseLine.CPoint( i ), 0 ),
                                 "Tuning pattern is not hittable on its own baseline" );
        }

        BOX2I bbox = pattern->GetBoundingBox();

        BOOST_CHECK_MESSAGE( bbox.Contains( baseLine.BBox() ),
                             "Tuning pattern bounding box does not cover its baseline" );

        for( BOARD_ITEM* item : pattern->GetBoardItems() )
        {
            BOOST_CHECK_MESSAGE( bbox.Contains( item->GetBoundingBox() ),
                                 "Tuning pattern bounding box does not cover its member copper" );
        }
    }

    BOOST_CHECK_EQUAL( checked, 8 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/24847
// Keepout regions defined inside an Altium footprint must be imported at the footprint's board
// location. The importer keeps the Altium absolute coordinates instead of re-basing them to the
// footprint origin, so the keepout zone lands far from the footprint that owns it.
BOOST_AUTO_TEST_CASE( Issue24847_FootprintKeepoutPlacement )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24847/PCB1.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );
    BOOST_REQUIRE_GT( board->Footprints().size(), 0 );

    BOOST_CHECK_EQUAL( board->GetDesignSettings().m_CopperEdgeClearance, pcbIUScale.mmToIU( 0.4 ) );

    int keepoutZoneCount = 0;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        const VECTOR2I fpPos = footprint->GetPosition();

        for( ZONE* zone : footprint->Zones() )
        {
            keepoutZoneCount++;

            const VECTOR2I zoneCenter = zone->GetBoundingBox().GetCenter();
            const double   distMm = ( zoneCenter - fpPos ).EuclideanNorm() / 1e6;

            BOOST_TEST_MESSAGE( "footprint " << footprint->GetReference().ToStdString() << " at (" << fpPos.x << ","
                                             << fpPos.y << ") keepout center (" << zoneCenter.x << "," << zoneCenter.y
                                             << ") dist " << distMm << " mm" );

            // A footprint-local keepout sits on its footprint anchor; the pre-fix regression put
            // it over 100mm away, so anything past a couple of mm is a placement failure.
            BOOST_CHECK_MESSAGE( distMm < 2.0, "Keepout in footprint " << footprint->GetReference().ToStdString()
                                                                       << " is " << distMm
                                                                       << " mm from its footprint origin" );
        }
    }

    // PCB1.PcbDoc carries exactly three footprint-local keepouts (Z1, Z2, R1); dropping any is a
    // regression the placement check alone would not catch.
    BOOST_CHECK_EQUAL( keepoutZoneCount, 3 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/13750
// Copper regions can carry a soldermask relief; the importer dropped it, losing the aperture
BOOST_AUTO_TEST_CASE( RegionSolderMaskExpansion )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir()
                           + "plugins/altium/issue13750/"
                             "altium2kicad_region_soldermask_expansion.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );
    BOOST_REQUIRE( board );

    std::vector<PCB_SHAPE*> copperPolys;
    std::vector<PCB_SHAPE*> maskPolys;

    for( BOARD_ITEM* item : board->Drawings() )
    {
        if( item->Type() != PCB_SHAPE_T )
            continue;

        PCB_SHAPE* shape = static_cast<PCB_SHAPE*>( item );

        if( shape->GetShape() != SHAPE_T::POLY )
            continue;

        if( shape->GetLayer() == F_Cu )
            copperPolys.push_back( shape );
        else if( shape->GetLayer() == F_Mask )
            maskPolys.push_back( shape );
    }

    // Two top-copper regions, exactly one of which carries the soldermask relief
    BOOST_REQUIRE_EQUAL( copperPolys.size(), 2 );
    BOOST_REQUIRE_EQUAL( maskPolys.size(), 1 );

    // Zero expansion here, so the mask aperture must exactly match its region, not just overlap it,
    // and must match exactly one region, else an off-by-one primitive association would still pass
    PCB_SHAPE* mask = maskPolys.front();
    int        exactMatches = 0;

    for( PCB_SHAPE* copper : copperPolys )
    {
        SHAPE_POLY_SET missing = copper->GetPolyShape().CloneDropTriangulation();
        missing.BooleanSubtract( mask->GetPolyShape() );

        SHAPE_POLY_SET extra = mask->GetPolyShape().CloneDropTriangulation();
        extra.BooleanSubtract( copper->GetPolyShape() );

        if( missing.IsEmpty() && extra.IsEmpty() )
            exactMatches++;
    }

    BOOST_CHECK_MESSAGE( exactMatches == 1, "F_Mask relief aperture must exactly match exactly one copper region" );
}


// A component copper region carries a net in Altium, but as a custom pad it used to import
// unconnected, breaking every connection the part makes through its own copper
BOOST_AUTO_TEST_CASE( ComponentCopperRegionNets )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    int regionCount = 0;
    int connectedCount = 0;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            PCB_LAYER_ID copperLayer = pad->IsOnLayer( F_Cu ) ? F_Cu : B_Cu;

            // Region pads sit on a 1 IU anchor, and one that touches its pad takes that number
            if( pad->GetShape( copperLayer ) != PAD_SHAPE::CUSTOM || pad->GetSize( copperLayer ).x > 1 )
                continue;

            regionCount++;

            if( pad->GetNetCode() > 0 )
            {
                connectedCount++;
                BOOST_CHECK( !pad->GetNetname().IsEmpty() );
            }
        }
    }

    BOOST_REQUIRE_GT( regionCount, 0 );
    BOOST_CHECK_GT( connectedCount, 0 );
}


// Netted component copper must join the pad it touches, or it is left behind when the part moves
BOOST_AUTO_TEST_CASE( ComponentCopperJoinsItsPad )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    int joined = 0;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            PCB_LAYER_ID copperLayer = pad->IsOnLayer( F_Cu ) ? F_Cu : B_Cu;

            if( pad->GetShape( copperLayer ) == PAD_SHAPE::CUSTOM && pad->GetSize( copperLayer ).x <= 1
                && pad->GetNetCode() > 0 && !pad->GetNumber().IsEmpty() )
            {
                joined++;
            }
        }
    }

    BOOST_TEST_MESSAGE( "joined " << joined );
    BOOST_CHECK_GT( joined, 0 );
}


/**
 * Component copper regions become custom pads whose primitives are built in board coordinates,
 * but a PAD defaults to its footprint's angle and serializes the footprint-relative one, so the
 * geometry is rotated twice unless the absolute orientation is forced to zero.
 */
BOOST_AUTO_TEST_CASE( ComponentCopperRegionOrientation )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    int regionCount = 0;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        if( footprint->GetOrientation().IsZero() )
            continue;

        for( PAD* pad : footprint->Pads() )
        {
            PCB_LAYER_ID copperLayer = pad->IsOnLayer( F_Cu ) ? F_Cu : B_Cu;

            // Region-derived pads are the custom-shaped ones Altium left without a number
            if( pad->GetShape( copperLayer ) != PAD_SHAPE::CUSTOM || !pad->GetNumber().IsEmpty() )
                continue;

            regionCount++;

            // PAD normalizes the library-frame angle, so cancelling the footprint rotation
            // leaves the absolute angle at a full turn rather than at zero
            EDA_ANGLE absolute = pad->GetOrientation();
            absolute.Normalize();

            BOOST_CHECK_MESSAGE( absolute.IsZero(),
                                 wxString::Format( wxT( "Region pad in %s is rotated %.1f degrees" ),
                                                   footprint->GetReference(), absolute.AsDegrees() ) );
            BOOST_CHECK( !pad->GetFPRelativeOrientation().IsZero() );
        }
    }

    BOOST_REQUIRE_GT( regionCount, 0 );
}


// The importer recentres the board on the page after parsing and shifts both origins by that same
// vector, so only the origin's offset from the board outline survives the move
static void checkImportedOriginOffset( PCB_IO_ALTIUM_DESIGNER& aPlugin, const std::string& aRelativePath,
                                       double aExpectedXmm, double aExpectedYmm )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + aRelativePath;

    std::unique_ptr<BOARD> board = aPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE( board );

    const BOARD_DESIGN_SETTINGS& bds = board->GetDesignSettings();

    // Altium carries a single relative origin, so both KiCad origins have to land on it
    BOOST_CHECK( bds.GetGridOrigin() == bds.GetAuxOrigin() );

    BOX2I outline = board->GetBoardEdgesBoundingBox();

    BOOST_REQUIRE_GT( outline.GetArea(), 0 );

    double offsetXmm = pcbIUScale.IUTomm( bds.GetGridOrigin().x - outline.GetLeft() );
    double offsetYmm = pcbIUScale.IUTomm( bds.GetGridOrigin().y - outline.GetTop() );

    // Absorbs the edge-cut stroke width the bounding box adds, far below the tens of millimetres
    // separating the relative origin from the sheet corner on these boards
    const double toleranceMm = 1.0;

    BOOST_CHECK_MESSAGE( std::abs( offsetXmm - aExpectedXmm ) < toleranceMm,
                         wxString::Format( "%s: origin sits %.3f mm right of the outline corner, "
                                           "expected %.3f",
                                           aRelativePath, offsetXmm, aExpectedXmm ) );

    BOOST_CHECK_MESSAGE( std::abs( offsetYmm - aExpectedYmm ) < toleranceMm,
                         wxString::Format( "%s: origin sits %.3f mm below the outline corner, "
                                           "expected %.3f",
                                           aRelativePath, offsetYmm, aExpectedYmm ) );
}


// https://gitlab.com/kicad/code/kicad/-/issues/25057
BOOST_AUTO_TEST_CASE( RelativeOriginNotSheetCorner )
{
    // The sheet corner would land 186.600/142.375 mm from these offsets
    checkImportedOriginOffset( m_altiumPlugin, "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc", 46.300,
                               7.400 );

    // Origin sits on the left edge; the sheet corner would land 51.308/50.165 mm away
    checkImportedOriginOffset( m_altiumPlugin, "plugins/altium/issue24847/PCB1.PcbDoc", 0.000, 15.000 );
}


// https://gitlab.com/kicad/code/kicad/-/issues/25362
// FB36 has two component bodies naming one model; the importer used to hash and link the
// freed duplicate that AddFile() had already dropped
BOOST_AUTO_TEST_CASE( SharedComponentBodyModelEmbeddedOnce )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue25362/OpenRex_V1I1_PCB_reduced.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath, nullptr );

    BOOST_REQUIRE_EQUAL( board->Footprints().size(), 1 );

    FOOTPRINT*            footprint = board->Footprints().front();
    const EMBEDDED_FILES* files = footprint->GetEmbeddedFiles();

    BOOST_REQUIRE_EQUAL( files->EmbeddedFileMap().size(), 1 );

    const std::shared_ptr<EMBEDDED_FILES::EMBEDDED_FILE>& file = files->EmbeddedFileMap().begin()->second;

    BOOST_CHECK_EQUAL( file->name, wxString( wxS( "C0603.step" ) ) );
    BOOST_CHECK( file->type == EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::MODEL );

    // A freed file yields garbage here rather than the STEP payload, and the exact length plus
    // the closing tag pin the inflate loop against silently truncating a model
    const std::string step( file->decompressedData.begin(), file->decompressedData.end() );

    BOOST_REQUIRE_EQUAL( step.size(), 126391u );
    BOOST_CHECK( step.starts_with( "ISO-10303-21;" ) );
    BOOST_CHECK( step.ends_with( "END-ISO-10303-21;\r\n" ) );

    // CompressAndEncode runs on a worker thread against the file AddFile() handed back, so an
    // empty payload means that thread wrote into freed memory instead
    BOOST_CHECK_GT( file->compressedEncodedData.size(), 0 );
    BOOST_CHECK( file->Validate() );

    // Both bodies keep their own placement but must resolve to the one embedded model
    BOOST_REQUIRE_EQUAL( footprint->Models().size(), 2 );

    for( const FP_3DMODEL& model : footprint->Models() )
        BOOST_CHECK_EQUAL( model.m_Filename, file->GetLink() );
}


// The MID6 copper polygon of TI's TIDA-00204_revE3_PCB.PcbDoc, whose third vertex reads
// -111339.9634mil.  That is 2.8 m, past the int range, so it used to clamp to INT_MIN + 8 and
// stretch the zone across the whole coordinate space
BOOST_AUTO_TEST_CASE( PolygonVertexOutsideCoordinateRangeIsDiscarded )
{
    std::map<wxString, wxString> props = {
        { wxT( "VX0" ), wxT( "3481.9999mil" ) },    { wxT( "VY0" ), wxT( "2818.9999mil" ) },
        { wxT( "VX1" ), wxT( "3506.9999mil" ) },    { wxT( "VY1" ), wxT( "2843.9999mil" ) },
        { wxT( "VX2" ), wxT( "-111339.9634mil" ) }, { wxT( "VY2" ), wxT( "2834mil" ) },
        { wxT( "VX3" ), wxT( "3756.9998mil" ) },    { wxT( "VY3" ), wxT( "2834mil" ) },
        { wxT( "VX4" ), wxT( "3771.9999mil" ) },    { wxT( "VY4" ), wxT( "2818.9999mil" ) },
        { wxT( "VX5" ), wxT( "3772mil" ) },         { wxT( "VY5" ), wxT( "2634mil" ) },
        { wxT( "VX6" ), wxT( "3757mil" ) },         { wxT( "VY6" ), wxT( "2619mil" ) },
        { wxT( "VX7" ), wxT( "3614.5mil" ) },       { wxT( "VY7" ), wxT( "2619.0001mil" ) },
        { wxT( "VX8" ), wxT( "3583.0001mil" ) },    { wxT( "VY8" ), wxT( "2587.5mil" ) },
        { wxT( "VX9" ), wxT( "3573.9998mil" ) },    { wxT( "VY9" ), wxT( "2587.4999mil" ) },
        { wxT( "VX10" ), wxT( "3542.5005mil" ) },   { wxT( "VY10" ), wxT( "2619.0001mil" ) },
        { wxT( "VX11" ), wxT( "3522mil" ) },        { wxT( "VY11" ), wxT( "2619mil" ) },
        { wxT( "VX12" ), wxT( "3497mil" ) },        { wxT( "VY12" ), wxT( "2619mil" ) },
        { wxT( "VX13" ), wxT( "3482mil" ) },        { wxT( "VY13" ), wxT( "2634mil" ) },
        { wxT( "VX14" ), wxT( "3481.9999mil" ) },   { wxT( "VY14" ), wxT( "2818.9999mil" ) },
    };

    std::vector<ALTIUM_VERTICE> vertices;
    int                         discarded = 0;

    altium_parse_polygons( props, vertices, &discarded );

    BOOST_CHECK_EQUAL( discarded, 1 );
    BOOST_REQUIRE_EQUAL( vertices.size(), 14 );

    BOX2I bbox;

    for( const ALTIUM_VERTICE& vertex : vertices )
        bbox.Merge( vertex.position );

    // The representable vertices span 7.366 x 6.5151 mm around x = 88.4 mm; keeping the clamped
    // one put the left edge at INT_MIN + 8 and overflowed the width itself
    BOOST_CHECK_EQUAL( bbox.GetLeft(), 88442800 );
    BOOST_CHECK_EQUAL( bbox.GetWidth(), 7366000 );
    BOOST_CHECK_EQUAL( bbox.GetHeight(), 6515100 );

    // Every survivor keeps its own coordinates, so nothing was renumbered or shifted
    BOOST_CHECK_EQUAL( vertices[1].position, VECTOR2I( 89077800, -72237600 ) );
    BOOST_CHECK_EQUAL( vertices[2].position, VECTOR2I( 95427800, -71983600 ) );
}


/**
 * Altium net names are not case sensitive, so board and schematic may spell the same net
 * differently. A project import must take the schematic casing. A board imported alone must
 * keep the names stored in the file.
 *
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/25374
 */
BOOST_AUTO_TEST_CASE( NetNamesTakeSchematicCase )
{
    std::string dataDir = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue25374/";

    std::map<std::string, UTF8> props;
    props["sch0"] = dataDir + "altium_import_netname.SchDoc";

    PCB_IO_ALTIUM_CIRCUIT_STUDIO plugin;
    std::unique_ptr<BOARD>       board = plugin.LoadBoard( dataDir + "altium_import_netname.CSPcbDoc", &props );

    BOOST_CHECK( board->FindNet( wxT( "all_low_letter" ) ) );
    BOOST_CHECK( board->FindNet( wxT( "UperCamelCase" ) ) );
    BOOST_CHECK( board->FindNet( wxT( "lowerCamelCase" ) ) );
    BOOST_CHECK( board->FindNet( wxT( "ALL_BIG_LETTER" ) ) );
    BOOST_CHECK( board->FindNet( wxT( "GND" ) ) );
    BOOST_CHECK( !board->FindNet( wxT( "ALL_LOW_LETTER" ) ) );

    PCB_IO_ALTIUM_CIRCUIT_STUDIO standalonePlugin;
    std::unique_ptr<BOARD> standaloneBoard = standalonePlugin.LoadBoard( dataDir + "altium_import_netname.CSPcbDoc" );

    BOOST_CHECK( standaloneBoard->FindNet( wxT( "ALL_LOW_LETTER" ) ) );
    BOOST_CHECK( !standaloneBoard->FindNet( wxT( "all_low_letter" ) ) );
}


/**
 * Older Altium and Protel versions saved binary boards as .pcb, the same compound file as a
 * .PcbDoc.  Such a board must be recognised and read like a .PcbDoc, so that Altium project import
 * can open it.
 *
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/26133
 */
BOOST_AUTO_TEST_CASE( Issue26133_BinaryPcbExtension )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue26133/protel_binary.pcb";

    BOOST_CHECK( m_altiumPlugin.CanReadBoard( dataPath ) );
    BOOST_CHECK_EQUAL( PCB_IO_MGR::FindPluginTypeFromBoardPath( dataPath ), PCB_IO_MGR::ALTIUM_DESIGNER );

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    BOOST_REQUIRE_EQUAL( board->Footprints().size(), 1 );
    BOOST_CHECK_EQUAL( board->Footprints().front()->GetReference(), wxT( "R24" ) );
    BOOST_CHECK_EQUAL( board->Footprints().front()->Pads().size(), 2 );
}


/**
 * Altium lets a non-plated hole carry copper, a pad number and a net, which a KiCad NPTH pad
 * cannot.  The importer keeps the bare hole, on the net, and adds a numbered SMD pad of the copper
 * on each outer side Altium has copper on, so the pin, its net and its copper all survive.  A
 * layer without copper must not be left with the zero size Altium writes, an invalid padstack.
 */
BOOST_AUTO_TEST_CASE( NpthPadCopperKeepsNumberAndNet )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/npth_copper/npth_copper.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    auto footprintByRef = [&]( const wxString& aReference ) -> FOOTPRINT*
    {
        for( FOOTPRINT* footprint : board->Footprints() )
        {
            if( footprint->GetReference() == aReference )
                return footprint;
        }

        return nullptr;
    };

    // The NPTH pad of the given drill and the pads sharing its position, hole first
    auto holeAndCopper = [&]( FOOTPRINT* aFootprint, int aDrill )
    {
        std::vector<PAD*> pads;

        for( PAD* pad : aFootprint->Pads() )
        {
            if( pad->GetAttribute() == PAD_ATTRIB::NPTH && pad->GetDrillSize().x == aDrill )
                pads.push_back( pad );
        }

        if( pads.size() != 1 )
            return pads;

        for( PAD* pad : aFootprint->Pads() )
        {
            if( pad != pads[0] && pad->GetPosition() == pads[0]->GetPosition() )
                pads.push_back( pad );
        }

        return pads;
    };

    const VECTOR2I copperSize( pcbIUScale.mmToIU( 3.0 ), pcbIUScale.mmToIU( 3.0 ) );
    const VECTOR2I holeSize( pcbIUScale.mmToIU( 1.5 ), pcbIUScale.mmToIU( 1.5 ) );

    auto checkHole = [&]( PAD* aHole, const wxString& aNet )
    {
        BOOST_CHECK( aHole->GetAttribute() == PAD_ATTRIB::NPTH );
        BOOST_CHECK( aHole->GetNumber().IsEmpty() );
        BOOST_CHECK_EQUAL( aHole->GetNetname(), aNet );
        BOOST_CHECK( aHole->GetDrillSize() == holeSize );

        // No copper on the outer layers, and no zero-size layer anywhere
        BOOST_CHECK( aHole->GetSize( F_Cu ) == holeSize );
        BOOST_CHECK( aHole->GetSize( B_Cu ) == holeSize );

        aHole->Padstack().ForEachUniqueLayer(
                [&]( PCB_LAYER_ID aLayer )
                {
                    BOOST_CHECK( aHole->GetSize( aLayer ).x > 0 );
                    BOOST_CHECK( aHole->GetSize( aLayer ).y > 0 );
                } );

        BOOST_CHECK( !aHole->FlashLayer( F_Cu ) );
        BOOST_CHECK( !aHole->FlashLayer( B_Cu ) );
    };

    auto checkCopper = [&]( PAD* aCopper, PCB_LAYER_ID aLayer, PCB_LAYER_ID aMask, const wxString& aNet )
    {
        BOOST_CHECK( aCopper->GetAttribute() == PAD_ATTRIB::SMD );
        BOOST_CHECK_EQUAL( aCopper->GetNumber(), wxT( "1" ) );
        BOOST_CHECK_EQUAL( aCopper->GetNetname(), aNet );
        BOOST_CHECK( aCopper->GetShape( aLayer ) == PAD_SHAPE::CIRCLE );
        BOOST_CHECK( aCopper->GetSize( aLayer ) == copperSize );
        BOOST_CHECK( aCopper->GetLayerSet() == LSET( { aLayer, aMask } ) );
    };

    // Copper on both sides: the hole and two numbered pads, joined as one pin
    FOOTPRINT* bothSides = footprintByRef( wxT( "R24" ) );
    BOOST_REQUIRE( bothSides );

    std::vector<PAD*> pads = holeAndCopper( bothSides, holeSize.x );
    BOOST_REQUIRE_EQUAL( pads.size(), 3 );
    checkHole( pads[0], wxT( "VCC" ) );
    checkCopper( pads[1], F_Cu, F_Mask, wxT( "VCC" ) );
    checkCopper( pads[2], B_Cu, B_Mask, wxT( "VCC" ) );
    BOOST_CHECK( bothSides->GetDuplicatePadNumbersAreJumpers() );

    // The ordinary plated pad beside it is untouched, and keeps the footprint through hole
    BOOST_CHECK_EQUAL( bothSides->Pads().size(), 4 );
    BOOST_CHECK( bothSides->GetAttributes() & FP_THROUGH_HOLE );

    // Copper on the bottom only: one numbered pad there, and no copper or zero size on top
    FOOTPRINT* bottomOnly = footprintByRef( wxT( "R23" ) );
    BOOST_REQUIRE( bottomOnly );

    pads = holeAndCopper( bottomOnly, holeSize.x );
    BOOST_REQUIRE_EQUAL( pads.size(), 2 );
    checkHole( pads[0], wxT( "Top_Layer_Single" ) );
    checkCopper( pads[1], B_Cu, B_Mask, wxT( "Top_Layer_Single" ) );

    // A plain mounting hole, with no copper beyond the hole, stays a single unnumbered NPTH pad
    pads = holeAndCopper( bottomOnly, pcbIUScale.mmToIU( 2.0 ) );
    BOOST_REQUIRE_EQUAL( pads.size(), 1 );
    BOOST_CHECK( pads[0]->GetAttribute() == PAD_ATTRIB::NPTH );
    BOOST_CHECK_EQUAL( pads[0]->GetNetCode(), NETINFO_LIST::UNCONNECTED );

    // The copper of a hole makes no surface-mount part
    BOOST_CHECK( !( bottomOnly->GetAttributes() & ( FP_SMD | FP_THROUGH_HOLE ) ) );
}


/**
 * Altium treats the pads of a component that share a number as one pin, joined inside the part.
 * KiCad must be told, or it wants copper between them; but pads Altium has on two different nets
 * are not joined, since that would be a short.
 */
BOOST_AUTO_TEST_CASE( DuplicatePadNumbersAreJumpers )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/duplicate_pad_numbers/duplicate_pad_numbers.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    std::map<wxString, bool> jumpers;

    for( FOOTPRINT* footprint : board->Footprints() )
        jumpers[footprint->GetReference()] = footprint->GetDuplicatePadNumbersAreJumpers();

    BOOST_REQUIRE_EQUAL( jumpers.size(), 3 );
    BOOST_CHECK( jumpers[wxT( "R24" )] );  // two pads "1" on one net
    BOOST_CHECK( !jumpers[wxT( "R23" )] ); // two pads "1" on different nets
    BOOST_CHECK( jumpers[wxT( "R22" )] );  // two pads "1" on no net
}


/**
 * Altium keeps duplicate primitives, and tracks a few nanometres long that KiCad's 10 nm grid
 * turns into zero-length ones.  A duplicate, or a dot inside same-net copper, adds nothing and is
 * dropped; a dot standing alone is real copper and stays.
 */
BOOST_AUTO_TEST_CASE( RedundantTracksAreDropped )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/redundant_tracks/redundant_tracks.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    int dots = 0;
    int segments = 0;

    for( PCB_TRACK* track : board->Tracks() )
    {
        if( track->Type() != PCB_TRACE_T )
            continue;

        if( track->GetStart() == track->GetEnd() )
        {
            dots++;

            // the one left is the free-standing 0.3 mm dot, not the one inside pad 1
            BOOST_CHECK_EQUAL( track->GetWidth(), pcbIUScale.mmToIU( 0.3 ) );
        }
        else
        {
            segments++;
        }
    }

    BOOST_CHECK_EQUAL( dots, 1 );
    BOOST_CHECK_EQUAL( segments, 1 );
}


/**
 * Altium reads its coordinates onto a 10 nm grid, so a track whose ends are a unit or two apart in
 * Altium's units ends up equal or one grid step long.  It adds no more copper than a zero-length
 * one, so both are dropped inside other copper of their net and kept alone; a track longer than a
 * step is neither.
 */
BOOST_AUTO_TEST_CASE( SubStepTracksAreDotsToo )
{
    BOARD                 board;
    LAYER_MAPPING_HANDLER layerMappingHandler;
    ALTIUM_PCB            importer( &board, nullptr, layerMappingHandler );

    constexpr int step = 10; // nm, the grid Altium's coordinates are read onto
    const int     width = pcbIUScale.mmToIU( 0.2 );
    const int     mm = pcbIUScale.mmToIU( 1.0 );

    auto addTrack = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth = 0 )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );

        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( aWidth ? aWidth : width );
        track->SetLayer( F_Cu );
        board.Add( track, ADD_MODE::APPEND );
    };

    addTrack( VECTOR2I( 0, 0 ), VECTOR2I( 10 * mm, 0 ) );                // carries the others
    addTrack( VECTOR2I( 2 * mm, 0 ), VECTOR2I( 2 * mm, 0 ) );            // zero length, covered
    addTrack( VECTOR2I( 4 * mm, 0 ), VECTOR2I( 4 * mm + step, 0 ) );     // one step, covered
    addTrack( VECTOR2I( 6 * mm, 0 ), VECTOR2I( 6 * mm + 2 * step, 0 ) ); // two steps, covered
    addTrack( VECTOR2I( 7 * mm, 0 ), VECTOR2I( 9 * mm, 0 ), 2 * width ); // wider, so a nudged dot fits
    addTrack( VECTOR2I( 8 * mm, 0 ), VECTOR2I( 8 * mm + step, step ) );  // one step each way, covered
    addTrack( VECTOR2I( 0, 5 * mm ), VECTOR2I( step, 5 * mm ) );         // one step, alone

    ALTIUM_PCB_IMPORT_FIXTURE::removeRedundantTracks( importer );

    std::set<std::pair<int, int>> left;

    for( PCB_TRACK* track : board.Tracks() )
        left.insert( { track->GetStart().x, track->GetStart().y } );

    BOOST_CHECK_EQUAL( board.Tracks().size(), 4 );
    BOOST_CHECK( left.count( { 0, 0 } ) );      // the carrier
    BOOST_CHECK( left.count( { 6 * mm, 0 } ) ); // longer than a step: kept
    BOOST_CHECK( left.count( { 0, 5 * mm } ) ); // alone: real copper, kept
    BOOST_CHECK( !left.count( { 2 * mm, 0 } ) );
    BOOST_CHECK( !left.count( { 4 * mm, 0 } ) );
    BOOST_CHECK( !left.count( { 8 * mm, 0 } ) );
}


/**
 * An Altium hatched polygon whose tracks are as wide as its grid has no gap: Altium pours it
 * solid.  Imported as a hatch with a zero gap, KiCad's filler would draw an endless grid.
 */
BOOST_AUTO_TEST_CASE( HatchWithoutGapIsSolid )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/hatch_gap_zero/hatch_gap_zero.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    BOOST_REQUIRE_EQUAL( board->Zones().size(), 2 );

    for( ZONE* zone : board->Zones() )
    {
        if( zone->GetNetname() == wxT( "VCC" ) )
        {
            BOOST_CHECK( zone->GetFillMode() == ZONE_FILL_MODE::POLYGONS );
        }
        else
        {
            BOOST_CHECK( zone->GetFillMode() == ZONE_FILL_MODE::HATCH_PATTERN );
            BOOST_CHECK_EQUAL( zone->GetHatchGap(), pcbIUScale.mmToIU( 0.508 ) );
        }
    }
}


/**
 * Where two pours of different nets overlap, the one Altium's own fill gives the overlap to is
 * poured first, whatever order their pour indices give.  Pour 1 is poured first by its index but
 * Altium's fill leaves the overlap to pour 2.
 */
BOOST_AUTO_TEST_CASE( OverlappingPoursFollowAltiumFill )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/zone_priorities/zone_priorities.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );
    BOOST_REQUIRE_EQUAL( board->Zones().size(), 2 );

    // poured first by its index, the left one; the right one is what Altium's fill gives the overlap
    ZONE* first = board->Zones().front();
    ZONE* second = board->Zones().back();

    if( first->GetBoundingBox().GetLeft() > second->GetBoundingBox().GetLeft() )
        std::swap( first, second );

    BOOST_CHECK_NE( first->GetNetCode(), second->GetNetCode() );
    BOOST_CHECK_GT( second->GetAssignedPriority(), first->GetAssignedPriority() );
}


/**
 * Altium stores no fill for its internal planes, so the importer hands them to the caller to pour
 * (as the board loader and the import job do): every plane comes filled, and kept the board's
 * plane pullback (20 mil here) inside the board edge.
 */
BOOST_AUTO_TEST_CASE( InternalPlanesArePoured )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24654/PCB1.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );
    BOOST_REQUIRE( !m_altiumPlugin.GetZonesToFill().empty() );

    board->BuildConnectivity();

    ZONE_FILLER filler( board.get(), nullptr );
    filler.Fill( m_altiumPlugin.GetZonesToFill() );

    BOX2I inside = board->GetBoardEdgesBoundingBox();
    inside.Inflate( -pcbIUScale.mmToIU( 0.5 ) );

    int planes = 0;

    for( ZONE* zone : board->Zones() )
    {
        if( zone->GetIsRuleArea() || zone->GetLayerSet().count() != 1 || !IsInnerCopperLayer( zone->GetFirstLayer() ) )
            continue;

        PCB_LAYER_ID layer = zone->GetFirstLayer();
        planes++;

        BOOST_REQUIRE_MESSAGE( zone->HasFilledPolysForLayer( layer ) && !zone->GetFilledPolysList( layer )->IsEmpty(),
                               "plane on " + board->GetLayerName( layer ) + " is not filled" );

        BOX2I fill = zone->GetFilledPolysList( layer )->BBox();
        BOOST_CHECK_MESSAGE( inside.Contains( fill ),
                             "plane on " + board->GetLayerName( layer ) + " reaches the board edge" );
    }

    BOOST_CHECK_GT( planes, 0 );
}


/**
 * A forward slash is part of an Altium footprint name (SPDT/TOGGLE/PCB) and is kept, escaped in the
 * library id as the library importer names that footprint; only a Windows path is cut to its last
 * part.
 */
BOOST_AUTO_TEST_CASE( FootprintNameKeepsSlashes )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/footprint_name_slash/footprint_name_slash.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    std::set<wxString> names;

    for( FOOTPRINT* footprint : board->Footprints() )
        names.insert( footprint->GetFPID().GetUniStringLibItemName() );

    // the whole name, however the library id spells its slashes
    BOOST_CHECK( std::any_of( names.begin(), names.end(),
                              []( const wxString& aName )
                              {
                                  return aName.StartsWith( wxT( "SPDT" ) ) && aName.Contains( wxT( "TOGGLE" ) )
                                         && aName.EndsWith( wxT( "PCB" ) );
                              } ) );
    BOOST_CHECK( names.count( wxT( "SOT23" ) ) );
    BOOST_CHECK( !names.count( wxT( "PCB" ) ) );
}


/**
 * A 3D body Altium links to a STEP file of its own, rather than embedding it, keeps its model as
 * a reference to that file, with the body's placement.
 */
BOOST_AUTO_TEST_CASE( LinkedModelIsKept )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/linked_3d_model/linked_3d_model.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    BOOST_REQUIRE_EQUAL( board->Footprints().size(), 1 );

    const std::vector<FP_3DMODEL>& models = board->Footprints().front()->Models();

    BOOST_REQUIRE_EQUAL( models.size(), 1 );
    BOOST_CHECK_EQUAL( models.front().m_Filename, wxT( "linked_body.step" ) );
    BOOST_CHECK_CLOSE( models.front().m_Offset.z, 0.254, 1e-6 );
    BOOST_CHECK_CLOSE( std::abs( models.front().m_Rotation.z ), 90.0, 1e-6 );
}


/**
 * A courtyard drawn both as lines and as a region over the same edges is imported once, as the
 * lines; a courtyard that is only a region keeps it.
 */
BOOST_AUTO_TEST_CASE( DuplicateCourtyardIsDropped )
{
    std::string dataPath =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/duplicate_courtyard/duplicate_courtyard.PcbDoc";

    std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( board );

    std::map<wxString, std::pair<int, int>> courtyards; // reference -> (lines, polygons)

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        std::pair<int, int>& counts = courtyards[footprint->GetReference()];

        for( BOARD_ITEM* item : footprint->GraphicalItems() )
        {
            if( item->Type() != PCB_SHAPE_T || item->GetLayer() != F_CrtYd )
                continue;

            if( static_cast<PCB_SHAPE*>( item )->GetShape() == SHAPE_T::SEGMENT )
                counts.first++;
            else if( static_cast<PCB_SHAPE*>( item )->GetShape() == SHAPE_T::POLY )
                counts.second++;
        }
    }

    BOOST_REQUIRE_EQUAL( courtyards.size(), 2 );
    BOOST_CHECK_EQUAL( courtyards[wxT( "R24" )].first, 4 );
    BOOST_CHECK_EQUAL( courtyards[wxT( "R24" )].second, 0 );
    BOOST_CHECK_EQUAL( courtyards[wxT( "R23" )].first, 0 );
    BOOST_CHECK_EQUAL( courtyards[wxT( "R23" )].second, 1 );
}


/**
 * A project import can make the board's net classes before the board is read: the schematic
 * import creates them from the same Altium project.  The board's class of the same name is then
 * that class, its nets assigned to it, and no conflict is reported.
 */
BOOST_AUTO_TEST_CASE( NetclassMergesIntoExistingClass )
{
    std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/HiFive/HiFive1.B01.PcbDoc";

    std::unique_ptr<BOARD> reference = m_altiumPlugin.LoadBoard( dataPath );
    BOOST_REQUIRE( reference );

    std::shared_ptr<NET_SETTINGS> referenceSettings = reference->GetDesignSettings().m_NetSettings;
    wxString                      className;

    for( const auto& [name, netclass] : referenceSettings->GetNetclasses() )
    {
        if( name != NETCLASS::Default )
        {
            className = name;
            break;
        }
    }

    BOOST_REQUIRE_MESSAGE( !className.IsEmpty(), "Test file must define a net class" );

    std::unique_ptr<BOARD>    board = std::make_unique<BOARD>();
    std::shared_ptr<NETCLASS> existing = std::make_shared<NETCLASS>( className, false );
    board->GetDesignSettings().m_NetSettings->SetNetclass( className, existing );

    WX_STRING_REPORTER     reporter;
    PCB_IO_ALTIUM_DESIGNER plugin;
    plugin.SetReporter( &reporter );
    plugin.LoadAndAppendBoard( dataPath, *board );

    std::shared_ptr<NET_SETTINGS> settings = board->GetDesignSettings().m_NetSettings;

    BOOST_CHECK( !reporter.GetMessages().Contains( wxT( "More than one Altium netclass" ) ) );
    BOOST_CHECK( settings->GetNetclasses().at( className ) == existing );
    BOOST_CHECK_EQUAL( settings->GetNetclassPatternAssignments().size(),
                       referenceSettings->GetNetclassPatternAssignments().size() );
}


namespace
{
using LAYER_PAIRS = std::vector<std::pair<PCB_LAYER_ID, PCB_LAYER_ID>>;


/// A board with User layers of the given names, in the order of their numbers from 1
std::unique_ptr<BOARD> boardWithUserLayers( const std::vector<wxString>& aNames )
{
    auto board = std::make_unique<BOARD>();
    LSET layers = board->GetEnabledLayers();

    for( size_t i = 0; i < aNames.size(); i++ )
        layers.set( static_cast<PCB_LAYER_ID>( User_1 + 2 * static_cast<int>( i ) ) );

    board->SetEnabledLayers( layers );

    for( size_t i = 0; i < aNames.size(); i++ )
        board->SetLayerName( static_cast<PCB_LAYER_ID>( User_1 + 2 * static_cast<int>( i ) ), aNames[i] );

    return board;
}


void checkPaired( const BOARD& aBoard, PCB_LAYER_ID aFront, PCB_LAYER_ID aBack )
{
    BOOST_CHECK_EQUAL( aBoard.FlipLayer( aFront ), aBack );
    BOOST_CHECK_EQUAL( aBoard.FlipLayer( aBack ), aFront );
    BOOST_CHECK( aBoard.GetLayerType( aFront ) == LT_FRONT );
    BOOST_CHECK( aBoard.GetLayerType( aBack ) == LT_BACK );
}


void checkOnItsOwn( const BOARD& aBoard, PCB_LAYER_ID aLayer )
{
    BOOST_CHECK_EQUAL( aBoard.FlipLayer( aLayer ), aLayer );

    // Neither side: an ordinary layer is auxiliary, and undefined once it has been saved and loaded
    const LAYER_T type = aBoard.GetLayerType( aLayer );
    BOOST_CHECK( type != LT_FRONT && type != LT_BACK );
}
} // namespace


/// The pairs of mechanical layers of boards made in Altium are pairs of User layers here, after a save and a load too;
/// a pair the board cannot hold is reported, once (#991)
BOOST_AUTO_TEST_CASE( MechanicalPairsAreFrontAndBackUserLayers )
{
    struct CASE
    {
        std::string           m_file;
        LAYER_PAIRS           m_paired;
        std::vector<wxString> m_reported; ///< the name of the front layer of each pair that is not one
    };

    const std::vector<CASE> cases = {
        // Pairs with no kind, each next to its other side
        { "issue25362/OpenRex_V1I1_PCB_reduced.PcbDoc", { { User_29, User_30 } }, {} },
        { "issue13750/altium2kicad_region_soldermask_expansion.PcbDoc",
          { { User_9, User_10 }, { User_13, User_14 } },
          {} },
        // Courtyard and 3D Body: the first is KiCad's own pair, the second has no layer of its own here
        { "issue24654/PCB1.PcbDoc", { { User_4, User_5 } }, {} },
        // Mechanical 13 and 23, far apart and named differently
        { "issue24456/Fastino_Ground_Isolator.PcbDoc", {}, { wxS( "Top 3D Body" ) } },
        // No pairs at all
        { "HiFive/HiFive1.B01.PcbDoc", {}, {} },
    };

    for( const CASE& testCase : cases )
    {
        BOOST_TEST_CONTEXT( testCase.m_file )
        {
            KI_TEST::CAPTURING_REPORTER reporter;
            m_altiumPlugin.SetReporter( &reporter );
            std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard(
                    KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/" + testCase.m_file, nullptr );
            m_altiumPlugin.SetReporter( nullptr );
            BOOST_REQUIRE( board );

            std::vector<wxString> reported;

            for( const KI_TEST::CAPTURING_REPORTER::MESSAGE& message : reporter.GetMessages() )
            {
                if( message.text.Contains( wxS( "are a pair in Altium" ) ) )
                    reported.push_back( message.text );
            }

            BOOST_REQUIRE_EQUAL( reported.size(), testCase.m_reported.size() );

            for( size_t i = 0; i < reported.size(); i++ )
                BOOST_CHECK( reported[i].Contains( wxS( "'" ) + testCase.m_reported[i] + wxS( "'" ) ) );

            const std::filesystem::path path =
                    std::filesystem::temp_directory_path() / "kictium_altium_layer_pairs.kicad_pcb";
            KI_TEST::DumpBoardToFile( *board, path.string() );
            std::unique_ptr<BOARD> loaded = KI_TEST::ReadBoardFromFile( path );
            std::filesystem::remove( path );
            BOOST_REQUIRE( loaded );

            for( const BOARD* checked : { board.get(), loaded.get() } )
            {
                std::set<PCB_LAYER_ID> inPairs;

                for( const auto& [front, back] : testCase.m_paired )
                {
                    checkPaired( *checked, front, back );
                    inPairs.insert( { front, back } );
                }

                for( PCB_LAYER_ID layer : LSET( LSET::UserDefinedLayersMask() & checked->GetEnabledLayers() ).Seq() )
                {
                    if( !inPairs.count( layer ) )
                        checkOnItsOwn( *checked, layer );
                }

                BOOST_CHECK_EQUAL( checked->FlipLayer( F_CrtYd ), B_CrtYd );
                BOOST_CHECK_EQUAL( checked->FlipLayer( F_Fab ), B_Fab );
            }
        }
    }
}


/// Names that match after the first dot pair two layers wherever they are (#991)
BOOST_AUTO_TEST_CASE( LayersWhoseNamesMatchPairAtAnyDistance )
{
    std::unique_ptr<BOARD> board =
            boardWithUserLayers( { wxS( "Back.Glue" ), wxS( "x" ), wxS( "y" ), wxS( "Front.Glue" ) } );

    BOOST_CHECK( PairUserLayers( *board, { { User_4, User_1 } } ).empty() );
    checkPaired( *board, User_4, User_1 );
    checkOnItsOwn( *board, User_2 );
    checkOnItsOwn( *board, User_3 );
}


/// A front layer whose own back is out of reach is not paired with the back of another pair that comes after it (#991)
BOOST_AUTO_TEST_CASE( ALayerIsNeverPairedWithAStranger )
{
    // 1 and 4 are a pair, and so are 5 and 2: the board would pair 1 with 2, which are next to each other
    std::unique_ptr<BOARD> board =
            boardWithUserLayers( { wxS( "Top A" ), wxS( "Bottom B" ), wxS( "z" ), wxS( "Bottom A" ), wxS( "Top B" ) } );

    board->SetLayerType( User_1, LT_FRONT );
    board->SetLayerType( User_2, LT_BACK );
    BOOST_REQUIRE_EQUAL( board->FlipLayer( User_1 ), User_2 );
    board->SetLayerType( User_1, LT_AUX );
    board->SetLayerType( User_2, LT_AUX );

    const LAYER_PAIRS unpaired = PairUserLayers( *board, { { User_5, User_2 }, { User_1, User_4 } } );

    BOOST_CHECK( unpaired == ( LAYER_PAIRS{ { User_1, User_4 }, { User_5, User_2 } } ) );

    for( PCB_LAYER_ID layer : { User_1, User_2, User_3, User_4, User_5 } )
        checkOnItsOwn( *board, layer );
}


/// The result is the same for every order of the pairs: the wrong ones are taken back by their front layer, and one
/// that holds once another is gone is kept (#991)
BOOST_AUTO_TEST_CASE( TheOrderOfThePairsHasNoPartInTheResult )
{
    // The first four have one name after the dot, so the board pairs 1 with 3 and 2 with 4, neither of which is asked
    // for. With 1 and 4 taken back, 2 and 3 are left to each other
    LAYER_PAIRS pairs = { { User_1, User_4 }, { User_2, User_3 }, { User_5, User_6 }, { User_7, User_9 } };

    do
    {
        std::unique_ptr<BOARD> board =
                boardWithUserLayers( { wxS( "a.Glue" ), wxS( "b.Glue" ), wxS( "c.Glue" ), wxS( "d.Glue" ), wxS( "Top" ),
                                       wxS( "Bottom" ), wxS( "p" ), wxS( "q" ), wxS( "r" ) } );

        BOOST_CHECK( PairUserLayers( *board, pairs ) == ( LAYER_PAIRS{ { User_1, User_4 }, { User_7, User_9 } } ) );
        checkPaired( *board, User_2, User_3 );
        checkPaired( *board, User_5, User_6 );

        for( PCB_LAYER_ID layer : { User_1, User_4, User_7, User_8, User_9 } )
            checkOnItsOwn( *board, layer );
    } while( std::next_permutation( pairs.begin(), pairs.end() ) );
}


/// What is no pair of User layers: a technical pair is one already, a layer paired with itself is nothing to report,
/// and a User layer cannot be the other side of a technical one, nor of two layers (#991)
BOOST_AUTO_TEST_CASE( OnlyUserLayersArePaired )
{
    std::unique_ptr<BOARD> board = boardWithUserLayers( { wxS( "one" ), wxS( "two" ), wxS( "three" ) } );

    BOOST_CHECK( PairUserLayers( *board, { { F_Fab, B_Fab }, { User_3, User_3 }, { User_1, User_2 } } ).empty() );
    checkPaired( *board, User_1, User_2 );
    checkOnItsOwn( *board, User_3 );

    board = boardWithUserLayers( { wxS( "one" ), wxS( "two" ), wxS( "three" ) } );
    const LAYER_T fabType = board->GetLayerType( F_Fab );
    BOOST_CHECK( PairUserLayers( *board, { { F_Fab, User_1 } } ) == ( LAYER_PAIRS{ { F_Fab, User_1 } } ) );
    BOOST_CHECK( board->GetLayerType( F_Fab ) == fabType ); // left as it was
    checkOnItsOwn( *board, User_1 );
    BOOST_CHECK_EQUAL( board->FlipLayer( F_Fab ), B_Fab );

    BOOST_CHECK( PairUserLayers( *board, { { User_1, User_2 }, { User_3, User_2 } } )
                 == ( LAYER_PAIRS{ { User_3, User_2 } } ) );
    checkPaired( *board, User_1, User_2 );
}


/// An arc's computed end misses the vertex beside it by a few nanometers, and that vertex is no corner of its own.
/// Two corners more than 10 nm apart are both kept, wherever they are
BOOST_AUTO_TEST_CASE( OutlineKeepsCornersApartAndDropsThoseBesideAnArcEnd )
{
    constexpr int R = 1000000; // 1 mm

    // A quarter circle about the origin from (R, 0) to (0, -R), as the file holds it: the y axis of its angles is up
    const ALTIUM_VERTICE arc( true, R, 0.0, 90.0, VECTOR2I( R, 0 ), VECTOR2I( 0, 0 ) );

    auto outlineOf = [&]( const VECTOR2I& aAfterArc, const VECTOR2I& aClosing )
    {
        SHAPE_LINE_CHAIN chain;
        HelperShapeLineChainFromAltiumVertices(
                chain, { arc, ALTIUM_VERTICE( aAfterArc ), ALTIUM_VERTICE( VECTOR2I( -R, -R ) ),
                         ALTIUM_VERTICE( VECTOR2I( -R, 0 ) ), ALTIUM_VERTICE( VECTOR2I( -R, 11 ) ),
                         ALTIUM_VERTICE( aClosing ) } );
        return chain;
    };

    const SHAPE_LINE_CHAIN beside = outlineOf( VECTOR2I( 0, -R - 3 ), VECTOR2I( R, 3 ) );
    const SHAPE_LINE_CHAIN apart = outlineOf( VECTOR2I( 0, -R - 11 ), VECTOR2I( R, 11 ) );

    // The point after the arc and the closing point are kept only where they are corners of their own
    BOOST_CHECK_EQUAL( apart.PointCount(), beside.PointCount() + 2 );

    auto hasPoint = []( const SHAPE_LINE_CHAIN& aChain, const VECTOR2I& aPoint )
    {
        return std::count( aChain.CPoints().begin(), aChain.CPoints().end(), aPoint ) == 1;
    };

    BOOST_CHECK( !hasPoint( beside, VECTOR2I( 0, -R - 3 ) ) );
    BOOST_CHECK( !hasPoint( beside, VECTOR2I( R, 3 ) ) );
    BOOST_CHECK( hasPoint( apart, VECTOR2I( 0, -R - 11 ) ) );
    BOOST_CHECK( hasPoint( apart, VECTOR2I( R, 11 ) ) );

    // Straight corners 11 nm apart, away from the arc
    BOOST_CHECK( hasPoint( beside, VECTOR2I( -R, 0 ) ) );
    BOOST_CHECK( hasPoint( beside, VECTOR2I( -R, 11 ) ) );
}


// A pad has one solder mask margin for both sides, so a via with two which becomes a pad takes one (#1169)
BOOST_AUTO_TEST_CASE( ViaPadTakesOneSolderMaskExpansion )
{
    // A through via of a footprint, 2 mm land and 0.5 mm hole, with a manual expansion for each side
    auto makeVia = []( int aFront, int aBack, bool aIsFrontTented )
    {
        constexpr size_t     LENGTH = 246;
        std::vector<uint8_t> record( 5 + LENGTH, 0 );
        uint8_t*             body = record.data() + 5;

        auto put = [&]( size_t aOffset, uint32_t aValue )
        {
            std::memcpy( body + aOffset, &aValue, sizeof( aValue ) );
        };

        // Altium's unit is 2.54 nm
        auto altium = []( int aValue )
        {
            return static_cast<uint32_t>( static_cast<int32_t>( std::lround( aValue / 2.54 ) ) );
        };

        record[0] = static_cast<uint8_t>( ALTIUM_RECORD::VIA );
        record[1] = static_cast<uint8_t>( LENGTH );

        body[1] = aIsFrontTented ? 0x20 : 0; // the flags
        body[3] = 0xFF;                      // no net
        body[4] = 0xFF;
        put( 21, altium( pcbIUScale.mmToIU( 2 ) ) );
        put( 25, altium( pcbIUScale.mmToIU( 0.5 ) ) );
        body[29] = static_cast<uint8_t>( ALTIUM_LAYER::TOP_LAYER );
        body[30] = static_cast<uint8_t>( ALTIUM_LAYER::BOTTOM_LAYER );
        put( 54, altium( aFront ) );
        body[66] = 0x02; // the expansion is manual
        put( 242, altium( aBack ) );

        auto content = std::make_unique<char[]>( record.size() );
        std::memcpy( content.get(), record.data(), record.size() );

        ALTIUM_BINARY_PARSER parser( content, record.size() );
        AVIA6                via( parser );

        BOOST_REQUIRE_EQUAL( via.is_tent_top, aIsFrontTented );
        BOOST_REQUIRE( via.soldermask_expansion_manual );
        return via;
    };

    const int front = pcbIUScale.mmToIU( 0.127 );
    const int back = pcbIUScale.mmToIU( 0.254 );

    BOARD                 board;
    FOOTPRINT             footprint( &board );
    WX_STRING_REPORTER    reporter;
    LAYER_MAPPING_HANDLER handler;
    ALTIUM_PCB            importer( &board, nullptr, handler, &reporter );

    auto check = [&]( const AVIA6& aVia, int aExpected )
    {
        PAD* pad = ALTIUM_PCB_IMPORT_FIXTURE::convertVia( importer, footprint, aVia );

        BOOST_CHECK_LE( std::abs( pad->Padstack().FrontOuterLayers().solder_mask_margin.value_or( 0 ) - aExpected ),
                        3 );
        BOOST_CHECK_LE( std::abs( pad->Padstack().BackOuterLayers().solder_mask_margin.value_or( 0 ) - aExpected ), 3 );
    };

    check( makeVia( front, back, false ), front );
    check( makeVia( front, front, false ), front );

    // A tented front has no opening for its expansion to change, so the back's is the one that counts
    check( makeVia( front, back, true ), back );

    ALTIUM_PCB_IMPORT_FIXTURE::reportTwoSidedMaskPads( importer );

    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "on each side: 2." ) ),
                         reporter.GetMessages().ToStdString() );
}


/// A text frame holds its text at the top, middle or bottom as Altium's does. The frames of this board were saved by
/// Altium: four aligned to the middle, two to the bottom (#1338)
BOOST_AUTO_TEST_CASE( TextFramesKeepTheirVerticalAlignment )
{
    const std::string pcbDoc =
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc";

    std::unique_ptr<BOARD>   board = m_altiumPlugin.LoadBoard( pcbDoc, nullptr, nullptr );
    std::map<int, int>       found;
    std::vector<BOARD_ITEM*> items( board->Drawings().begin(), board->Drawings().end() );

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        for( BOARD_ITEM* item : footprint->GraphicalItems() )
            items.push_back( item );
    }

    for( const BOARD_ITEM* item : items )
    {
        if( item->Type() == PCB_TEXTBOX_T )
            found[static_cast<const PCB_TEXTBOX*>( item )->GetVertJustify()]++;
    }

    BOOST_CHECK_EQUAL( found[GR_TEXT_V_ALIGN_TOP], 0 );
    BOOST_CHECK_EQUAL( found[GR_TEXT_V_ALIGN_CENTER], 4 );
    BOOST_CHECK_EQUAL( found[GR_TEXT_V_ALIGN_BOTTOM], 2 );
}

// A net's name takes the spelling which the schematic import gives it, where the schematic has it in two (#1349)
BOOST_AUTO_TEST_CASE( BoardNetsTakeTheSchematicsSpelling )
{
    KI_TEST::SCOPED_TEMP_DIR directory( "altium-net-case" );
    const wxString           schematic = directory.PathStr() + wxS( "/sheet.SchDoc" );

    // "vcc" twice against "Vcc" once; the board calls the net "VCC"
    wxFFile file( schematic, wxS( "wb" ) );
    BOOST_REQUIRE( file.Write( wxS( "|HEADER=Protel for Windows - Schematic Capture Ascii File Version 5.0|WEIGHT=1\n"
                                    "|RECORD=25|LOCATION.X=100|LOCATION.Y=100|TEXT=Vcc\n"
                                    "|RECORD=25|LOCATION.X=100|LOCATION.Y=200|TEXT=vcc\n"
                                    "|RECORD=25|LOCATION.X=100|LOCATION.Y=300|TEXT=vcc\n" ) ) );
    file.Close();

    std::map<std::string, UTF8> properties = { { "sch0", UTF8( schematic ) } };
    std::unique_ptr<BOARD>      board = m_altiumPlugin.LoadBoard(
            KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/npth_copper/npth_copper.PcbDoc", &properties );

    BOOST_REQUIRE( board );
    BOOST_CHECK( board->FindNet( wxS( "vcc" ) ) );
    BOOST_CHECK( !board->FindNet( wxS( "VCC" ) ) );
}


// The board takes the project's order of a net label and a power port, and without a project the label's (#1349)
BOOST_AUTO_TEST_CASE( BoardNetsFollowTheProjectsOrderOfNames )
{
    KI_TEST::SCOPED_TEMP_DIR directory( "altium-net-order" );
    const wxString           schematic = directory.PathStr() + wxS( "/sheet.SchDoc" );
    const wxString           project = directory.PathStr() + wxS( "/order.PrjPcb" );

    wxFFile file( schematic, wxS( "wb" ) );
    BOOST_REQUIRE( file.Write( wxS( "|HEADER=Protel for Windows - Schematic Capture Ascii File Version 5.0|WEIGHT=1\n"
                                    "|RECORD=25|LOCATION.X=100|LOCATION.Y=100|TEXT=vcc\n"
                                    "|RECORD=17|LOCATION.X=100|LOCATION.Y=200|TEXT=Vcc\n" ) ) );
    file.Close();

    for( int option : { -1, 0, 1 } )
    {
        std::map<std::string, UTF8> properties = { { "sch0", UTF8( schematic ) } };

        if( option >= 0 )
        {
            wxFFile settings( project, wxS( "wb" ) );
            BOOST_REQUIRE(
                    settings.Write( wxString::Format( wxS( "[Design]\nPowerPortNamesTakePriority=%d\n" ), option ) ) );
            settings.Close();
            properties.emplace( "project_file", UTF8( project ) );
        }

        std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard(
                KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/npth_copper/npth_copper.PcbDoc", &properties );

        BOOST_REQUIRE( board );
        BOOST_CHECK_MESSAGE( board->FindNet( option == 1 ? wxS( "Vcc" ) : wxS( "vcc" ) ), option );
    }
}


/// Footprints of the kinds Altium leaves out of its bill of materials come in left out of it: Standard (No BOM), which
/// Altium writes into the second version's field, and a net tie, in the first (#1355)
BOOST_AUTO_TEST_CASE( PartsWithoutABillOfMaterialsComeInLeftOut )
{
    const std::string directory = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/";

    for( const auto& [file, expected] : { std::pair<std::string, int>{ "HiFive/HiFive1.B01.PcbDoc", 12 },
                                          { "issue24456/Fastino_Ground_Isolator.PcbDoc", 8 },
                                          { "issue24847/PCB1.PcbDoc", 1 } } )
    {
        BOOST_TEST_CONTEXT( file )
        {
            std::unique_ptr<BOARD> board = m_altiumPlugin.LoadBoard( directory + file, nullptr, nullptr );
            int                    leftOut = 0;

            for( const FOOTPRINT* footprint : board->Footprints() )
                leftOut += !footprint->IsBoardOnly() && footprint->IsExcludedFromBOM();

            BOOST_CHECK_EQUAL( leftOut, expected );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()
