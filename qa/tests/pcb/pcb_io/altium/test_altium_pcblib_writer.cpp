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
 * @file test_altium_pcblib_writer.cpp
 *
 * PCB libraries written with ALTIUM_PCBLIB_WRITER and read back with PCB_IO_ALTIUM_DESIGNER, footprint by footprint.
 *
 * Nothing here opens the file in Altium Designer: that the importer reads back what the writer wrote shows
 * the writer and the reader agree, not that Altium agrees with either.
 */

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <common/io/altium/altium_binary_parser.h>
#include <io/altium/altium_writer_primitives.h>
#include <io/altium/compound_file_writer.h>
#include <compoundfilereader.h>
#include <pcb/pcb_io/altium/altium_pcb_losses.h>
#include <pcb/pcb_io/altium/altium_pcblib_writer.h>
#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>

#include "altium_authored_reference.h"

#include <board.h>
#include <convert_basic_shapes_to_polygon.h>
#include <embedded_files.h>
#include <footprint.h>
#include <font/font.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_circle.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <geometry/shape_segment.h>
#include <ki_exception.h>
#include <lseq.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <string_utils.h>
#include <trigo.h>
#include <zone.h>

#include <wx/dir.h>
#include <wx/filename.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <regex>
#include <memory>
#include <set>
#include <sstream>
#include <tuple>


namespace
{

/// What a comparison of two PCB libraries found, by kind, so a run over many libraries reports counts and never names
struct COMPARISON
{
    int                        m_footprints = 0;
    int                        m_pads = 0;
    int                        m_graphics = 0;
    int                        m_texts = 0;
    std::map<std::string, int> m_differences;
    std::map<std::string, int> m_losses;

    void Differ( const std::string& aKind ) { m_differences[aKind]++; }

    int DifferenceCount() const
    {
        int total = 0;

        for( const auto& [kind, count] : m_differences )
            total += count;

        return total;
    }

    void Add( const COMPARISON& aOther )
    {
        m_footprints += aOther.m_footprints;
        m_pads += aOther.m_pads;
        m_graphics += aOther.m_graphics;
        m_texts += aOther.m_texts;

        for( const auto& [kind, count] : aOther.m_differences )
            m_differences[kind] += count;

        for( const auto& [kind, count] : aOther.m_losses )
            m_losses[kind] += count;
    }
};


/// Altium holds a tenth of a micro-inch and the reader rounds to 10 nm, so a coordinate comes back within that
constexpr int LENGTH_TOLERANCE = 12;

/// Text is placed from the reader's own measure of the glyphs; the ink comes back within a few micrometers
constexpr int TEXT_TOLERANCE = 6000;


bool withinTolerance( int aLeft, int aRight, int aTolerance = LENGTH_TOLERANCE )
{
    return std::abs( aLeft - aRight ) <= aTolerance;
}


bool nearPoint( const VECTOR2I& aLeft, const VECTOR2I& aRight, int aTolerance = LENGTH_TOLERANCE )
{
    return withinTolerance( aLeft.x, aRight.x, aTolerance ) && withinTolerance( aLeft.y, aRight.y, aTolerance );
}


/// One primitive of a footprint's artwork in a form both a KiCad rectangle and four tracks come to
struct PRIMITIVE
{
    std::string         m_kind;
    int                 m_layer = 0;
    std::vector<double> m_values;
    int                 m_tolerance = LENGTH_TOLERANCE;
};


bool samePrimitive( const PRIMITIVE& aLeft, const PRIMITIVE& aRight )
{
    if( aLeft.m_kind != aRight.m_kind || aLeft.m_layer != aRight.m_layer
        || aLeft.m_values.size() != aRight.m_values.size() )
        return false;

    for( size_t i = 0; i < aLeft.m_values.size(); i++ )
    {
        // An area comes back within the error a curve is approximated to
        double tolerance = aLeft.m_kind == "area" ? ( i == 0 ? std::max( 1e4, aLeft.m_values[0] * 0.015 ) : 6000.0 )
                                                  : aLeft.m_tolerance;

        if( std::abs( aLeft.m_values[i] - aRight.m_values[i] ) > tolerance )
            return false;
    }

    return true;
}


/// A footprint's graphics as strokes (a segment, an arc, a circle) and filled areas
std::vector<PRIMITIVE> primitivesOf( const FOOTPRINT& aFootprint )
{
    std::vector<PRIMITIVE> result;

    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() != PCB_SHAPE_T )
            continue;

        const PCB_SHAPE* shape = static_cast<const PCB_SHAPE*>( item );
        int              layer = shape->GetLayer();

        // Altium has no layer to put these on; the writer says so, and what it leaves out is not compared
        if( layer == Eco1_User || layer == Eco2_User || layer == Margin )
            continue;

        if( shape->IsAnyFill() )
        {
            SHAPE_POLY_SET polygons;
            shape->TransformShapeToPolygon( polygons, shape->GetLayer(), 0, 500, ERROR_INSIDE );
            polygons.Simplify();

            BOX2I box = polygons.BBox();
            result.push_back(
                    { "area",
                      layer,
                      { polygons.Area(), static_cast<double>( box.GetLeft() ), static_cast<double>( box.GetTop() ),
                        static_cast<double>( box.GetRight() ), static_cast<double>( box.GetBottom() ) },
                      200 } );
            continue;
        }

        for( SHAPE* effective : shape->MakeEffectiveShapes( true ) )
        {
            auto addSegment = [&]( VECTOR2I aStart, VECTOR2I aEnd )
            {
                if( std::tie( aEnd.x, aEnd.y ) < std::tie( aStart.x, aStart.y ) )
                    std::swap( aStart, aEnd );

                result.push_back( { "segment",
                                    layer,
                                    { double( aStart.x ), double( aStart.y ), double( aEnd.x ), double( aEnd.y ),
                                      double( shape->GetWidth() ) } } );
            };

            if( effective->Type() == SH_SEGMENT )
            {
                SEG segment = static_cast<SHAPE_SEGMENT*>( effective )->GetSeg();
                addSegment( segment.A, segment.B );
            }
            else if( effective->Type() == SH_LINE_CHAIN )
            {
                const SHAPE_LINE_CHAIN* chain = static_cast<SHAPE_LINE_CHAIN*>( effective );

                for( int i = 0; i < chain->SegmentCount(); i++ )
                    addSegment( chain->CSegment( i ).A, chain->CSegment( i ).B );
            }
            else if( effective->Type() == SH_ARC )
            {
                const SHAPE_ARC* arc = static_cast<SHAPE_ARC*>( effective );
                VECTOR2I         start = arc->GetP0();
                VECTOR2I         end = arc->GetP1();

                if( std::tie( end.x, end.y ) < std::tie( start.x, start.y ) )
                    std::swap( start, end );

                VECTOR2I mid = arc->GetArcMid();

                if( arc->GetP0() == arc->GetP1() )
                {
                    result.push_back( { "circle",
                                        layer,
                                        { double( arc->GetCenter().x ), double( arc->GetCenter().y ),
                                          double( arc->GetRadius() ), double( shape->GetWidth() ) } } );
                    delete effective;
                    continue;
                }

                result.push_back( { "arc",
                                    layer,
                                    { double( arc->GetCenter().x ), double( arc->GetCenter().y ),
                                      double( arc->GetRadius() ), double( start.x ), double( start.y ), double( end.x ),
                                      double( end.y ), double( mid.x ), double( mid.y ), double( shape->GetWidth() ) },
                                    80 } );
            }
            else if( effective->Type() == SH_CIRCLE )
            {
                const SHAPE_CIRCLE* circle = static_cast<SHAPE_CIRCLE*>( effective );
                result.push_back( { "circle",
                                    layer,
                                    { double( circle->GetCenter().x ), double( circle->GetCenter().y ),
                                      double( circle->GetRadius() ), double( shape->GetWidth() ) } } );
            }

            delete effective;
        }
    }

    return result;
}


/// The strings a footprint's text is drawn from, with where the ink is
std::vector<PRIMITIVE> textsOf( const FOOTPRINT& aFootprint )
{
    std::vector<PRIMITIVE> result;

    auto addText = [&]( const EDA_TEXT& aText, const BOARD_ITEM& aItem, const std::string& aKind )
    {
        BOX2I ink = aText.GetEffectiveTextShape()->BBox();

        // A text of several lines comes back aligned to the left (#970), which KiCad boxes wider than the same lines
        // aligned otherwise: its right edge is not compared
        const bool isSeveralLines = aText.GetText().Contains( wxS( "\n" ) );

        std::string kind = aKind + ":" + std::string( aText.GetText().utf8_str() ) + ":"
                           + ( aText.IsMirrored() ? "m" : "-" ) + ( aText.IsItalic() ? "i" : "-" );

        if( std::getenv( "KICTIUM_PCBLIB_VERBOSE" ) )
        {
            std::cout << "    text size " << aText.GetTextSize().x << "x" << aText.GetTextSize().y << " angle "
                      << aText.GetTextAngleDegrees() << " h " << int( aText.GetHorizJustify() ) << " v "
                      << int( aText.GetVertJustify() ) << " bold " << aText.IsBold() << " thick "
                      << aText.GetTextThickness() << " font " << ( aText.GetFont() ? "set" : "default" ) << std::endl;
        }

        result.push_back( { kind,
                            static_cast<int>( aItem.GetLayer() ),
                            { double( aText.GetTextSize().y ), double( aText.GetEffectiveTextPenWidth() ),
                              double( ink.GetLeft() ), double( ink.GetTop() ),
                              double( isSeveralLines ? ink.GetLeft() : ink.GetRight() ), double( ink.GetBottom() ),
                              double( aText.GetTextSize().x ), double( aText.GetTextThickness() ) },
                            TEXT_TOLERANCE } );
    };

    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() == PCB_TEXT_T )
            addText( *static_cast<const PCB_TEXT*>( item ), *item, "text" );
    }

    // The reader places the reference and the value itself, from the courtyard and the pads, and gives them its own
    // thickness, so only their layers are compared; a designator and a comment are the same string however each
    // side spells it
    result.push_back( { "reference", static_cast<int>( aFootprint.Reference().GetLayer() ), {}, TEXT_TOLERANCE } );
    result.push_back( { "value", static_cast<int>( aFootprint.Value().GetLayer() ), {}, TEXT_TOLERANCE } );

    return result;
}


std::string describe( const PRIMITIVE& aPrimitive )
{
    std::ostringstream text;
    text << aPrimitive.m_kind << " layer " << aPrimitive.m_layer << ":";

    for( double value : aPrimitive.m_values )
        text << " " << value;

    return text.str();
}


/// Match two lists of primitives one to one, counting each one without a match as a difference
void matchPrimitives( const std::vector<PRIMITIVE>& aBefore, const std::vector<PRIMITIVE>& aAfter,
                      const std::string& aWhat, COMPARISON& aResult )
{
    std::vector<bool> used( aAfter.size(), false );

    for( const PRIMITIVE& before : aBefore )
    {
        bool isMatched = false;

        for( size_t i = 0; i < aAfter.size() && !isMatched; i++ )
        {
            if( !used[i] && samePrimitive( before, aAfter[i] ) )
            {
                used[i] = true;
                isMatched = true;
            }
        }

        if( !isMatched && std::getenv( "KICTIUM_PCBLIB_VERBOSE" ) )
            std::cout << "    before: " << describe( before ) << std::endl;

        if( !isMatched )
            aResult.Differ( aWhat + ".missing:" + before.m_kind.substr( 0, before.m_kind.find( ':' ) ) );
    }

    for( size_t i = 0; i < aAfter.size(); i++ )
    {
        if( !used[i] && std::getenv( "KICTIUM_PCBLIB_VERBOSE" ) )
            std::cout << "    after:  " << describe( aAfter[i] ) << std::endl;

        if( !used[i] )
            aResult.Differ( aWhat + ".extra:" + aAfter[i].m_kind.substr( 0, aAfter[i].m_kind.find( ':' ) ) );
    }
}


/// Compare the pads of two footprints; pads are paired by number and position
void comparePads( const FOOTPRINT& aBefore, const FOOTPRINT& aAfter, COMPARISON& aResult, bool aSkipExtensions )
{
    // Copper drawn over a pad is a pad of its own that the reader puts where its outline starts; the second pass of the
    // test, on a footprint the reader made, compares those
    auto isExtension = []( const PAD* aPad )
    {
        return aPad->GetAttribute() == PAD_ATTRIB::SMD && aPad->GetShape( PADSTACK::ALL_LAYERS ) == PAD_SHAPE::CUSTOM
               && aPad->GetSize( PADSTACK::ALL_LAYERS ).x <= 2 && aPad->GetLayerSet().count() == 1;
    };

    std::vector<const PAD*> beforePads;
    std::vector<const PAD*> after;

    for( const PAD* pad : aBefore.Pads() )
    {
        if( !aSkipExtensions || !isExtension( pad ) )
            beforePads.push_back( pad );
    }

    for( const PAD* pad : aAfter.Pads() )
    {
        if( !aSkipExtensions || !isExtension( pad ) )
            after.push_back( pad );
    }

    std::vector<bool> used( after.size(), false );

    aResult.m_pads += static_cast<int>( beforePads.size() );

    if( beforePads.size() != after.size() )
        aResult.Differ( "pad.count" );

    for( const PAD* before : beforePads )
    {
        int found = -1;

        for( size_t i = 0; i < after.size(); i++ )
        {
            if( !used[i] && after[i]->GetNumber() == before->GetNumber()
                && nearPoint( after[i]->GetPosition(), before->GetPosition() ) )
            {
                found = static_cast<int>( i );
                break;
            }
        }

        if( found < 0 )
        {
            aResult.Differ( "pad.unmatched" );
            continue;
        }

        used[found] = true;
        const PAD& other = *after[found];

        auto differ = [&]( const char* aKind )
        {
            aResult.Differ( std::string( "pad." ) + aKind );

            if( std::getenv( "KICTIUM_PCBLIB_VERBOSE" ) )
            {
                std::cout << "    pad " << aKind << " mode " << int( before->GetPadstackMode() ) << "/"
                          << int( other.GetPadstackMode() ) << " shapes F " << int( before->GetShape( F_Cu ) ) << "/"
                          << int( other.GetShape( F_Cu ) ) << " In1 " << int( before->GetShape( In1_Cu ) ) << "/"
                          << int( other.GetShape( In1_Cu ) ) << " B " << int( before->GetShape( B_Cu ) ) << "/"
                          << int( other.GetShape( B_Cu ) ) << " attr " << int( before->GetAttribute() ) << " layers "
                          << before->GetLayerSet().FmtHex() << " vs " << other.GetLayerSet().FmtHex() << " prims "
                          << before->GetPrimitives( F_Cu ).size() << "/" << other.GetPrimitives( F_Cu ).size()
                          << " anchor " << int( before->GetAnchorPadShape( F_Cu ) ) << " size "
                          << before->GetSize( F_Cu ).x << "x" << before->GetSize( F_Cu ).y << " pos "
                          << before->GetPosition().x << "," << before->GetPosition().y;

                for( const std::shared_ptr<PCB_SHAPE>& primitive : before->GetPrimitives( F_Cu ) )
                    std::cout << " [" << int( primitive->GetShape() ) << " f" << primitive->IsAnyFill() << " w"
                              << primitive->GetWidth() << "]";

                std::cout << std::endl;
            }
        };

        if( before->GetAttribute() != other.GetAttribute() )
            differ( "attribute" );

        EDA_ANGLE turn = ( before->GetOrientation() - other.GetOrientation() ).Normalize180();

        if( std::abs( turn.AsDegrees() ) > 0.001 )
            differ( "orientation" );

        if( before->GetPadstackMode() != other.GetPadstackMode() )
            differ( "padstack mode" );

        if( before->GetLayerSet() != other.GetLayerSet() )
        {
            // Altium has no pad without paste openings: the reader gives every surface mount pad its paste layer
            LSET extra = other.GetLayerSet() & ~before->GetLayerSet();
            LSET missing = before->GetLayerSet() & ~other.GetLayerSet();

            if( missing.none() && ( extra & ~LSET( { F_Paste, B_Paste } ) ).none() )
                aResult.m_losses["pad paste layer"]++;
            else
                differ( "layers" );
        }

        if( before->GetLocalSolderMaskMargin() != other.GetLocalSolderMaskMargin()
            && !( before->GetLocalSolderMaskMargin() && other.GetLocalSolderMaskMargin()
                  && withinTolerance( *before->GetLocalSolderMaskMargin(), *other.GetLocalSolderMaskMargin() ) ) )
        {
            differ( "mask margin" );
        }

        if( before->GetLocalSolderPasteMargin() != other.GetLocalSolderPasteMargin()
            && !( before->GetLocalSolderPasteMargin() && other.GetLocalSolderPasteMargin()
                  && withinTolerance( *before->GetLocalSolderPasteMargin(), *other.GetLocalSolderPasteMargin() ) ) )
        {
            differ( "paste margin" );
        }

        if( !withinTolerance( before->GetPadToDieLength(), other.GetPadToDieLength() ) )
            differ( "pad to die length" );

        if( before->HasHole() != other.HasHole() )
        {
            differ( "hole presence" );
        }
        else if( before->HasHole() )
        {
            if( before->GetDrillShape() != other.GetDrillShape() )
                differ( "drill shape" );

            if( !nearPoint( before->GetDrillSize(), other.GetDrillSize() ) )
                differ( "drill size" );
        }

        std::vector<PCB_LAYER_ID> layers = { F_Cu, B_Cu };

        if( before->GetPadstackMode() == PADSTACK::MODE::CUSTOM )
        {
            for( PCB_LAYER_ID layer : { In1_Cu, In2_Cu, In3_Cu, In4_Cu } )
                layers.push_back( layer );
        }
        else if( before->GetPadstackMode() == PADSTACK::MODE::FRONT_INNER_BACK )
        {
            layers.push_back( In1_Cu );
        }

        for( PCB_LAYER_ID layer : layers )
        {
            if( before->GetShape( layer ) != other.GetShape( layer ) )
            {
                // A trapezoid, or a chamfer that is not Altium's octagon, is written as an outline and read as one
                bool isOutline = before->GetShape( layer ) == PAD_SHAPE::TRAPEZOID
                                 || before->GetShape( layer ) == PAD_SHAPE::CHAMFERED_RECT;

                if( isOutline && other.GetShape( layer ) == PAD_SHAPE::CUSTOM )
                {
                    double areaBefore = before->GetEffectivePolygon( layer, ERROR_INSIDE )->Area();
                    double areaAfter = other.GetEffectivePolygon( layer, ERROR_INSIDE )->Area();

                    if( std::abs( areaBefore - areaAfter ) > std::max( 1e4, areaBefore * 0.01 ) )
                        differ( "custom outline" );
                    else
                        aResult.m_losses["pad outline became a custom shape"]++;
                }
                else
                {
                    differ( "shape" );
                }

                continue;
            }

            if( !nearPoint( before->GetSize( layer ), other.GetSize( layer ) ) )
                differ( "size" );

            if( before->HasHole() && !nearPoint( before->GetOffset( layer ), other.GetOffset( layer ) ) )
                differ( "hole offset" );

            if( before->GetShape( layer ) == PAD_SHAPE::ROUNDRECT
                && std::abs( before->GetRoundRectRadiusRatio( layer ) - other.GetRoundRectRadiusRatio( layer ) )
                           > 0.006 )
            {
                differ( "corner radius" );
            }

            if( before->GetShape( layer ) == PAD_SHAPE::CUSTOM )
            {
                double areaBefore = before->GetEffectivePolygon( layer, ERROR_INSIDE )->Area();
                double areaAfter = other.GetEffectivePolygon( layer, ERROR_INSIDE )->Area();

                if( std::abs( areaBefore - areaAfter ) > std::max( 1e4, areaBefore * 0.01 ) )
                    differ( "custom outline" );
            }
        }
    }
}


/// Rule areas are paired by outline area, layers and what they keep out
void compareRuleAreas( const FOOTPRINT& aBefore, const FOOTPRINT& aAfter, COMPARISON& aResult )
{
    auto describeZones = []( const FOOTPRINT& aFootprint )
    {
        std::vector<std::vector<double>> zones;

        for( const ZONE* zone : aFootprint.Zones() )
        {
            if( !zone->GetIsRuleArea() )
                continue;

            BOX2I box = zone->Outline()->BBox();
            zones.push_back( { SHAPE_POLY_SET( *zone->Outline() ).Area(),
                               double( zone->GetLayerSet().count() * 10 + zone->GetLayerSet().test( F_Cu ) * 2
                                       + zone->GetLayerSet().test( B_Cu ) ),
                               double( zone->GetDoNotAllowVias() ), double( zone->GetDoNotAllowTracks() ),
                               double( zone->GetDoNotAllowZoneFills() ), double( zone->GetDoNotAllowPads() ),
                               double( box.GetLeft() ), double( box.GetTop() ), double( box.GetRight() ),
                               double( box.GetBottom() ) } );
        }

        return zones;
    };

    std::vector<std::vector<double>> before = describeZones( aBefore );
    std::vector<std::vector<double>> after = describeZones( aAfter );
    std::vector<bool>                used( after.size(), false );

    for( const std::vector<double>& zone : before )
    {
        bool isMatched = false;

        for( size_t i = 0; i < after.size() && !isMatched; i++ )
        {
            if( used[i] )
                continue;

            bool isSame = std::abs( zone[0] - after[i][0] ) <= std::max( 1e4, zone[0] * 0.001 );

            for( size_t k = 1; k < zone.size(); k++ )
                isSame = isSame && std::abs( zone[k] - after[i][k] ) <= ( k >= 6 ? LENGTH_TOLERANCE : 0.5 );

            if( isSame )
            {
                used[i] = true;
                isMatched = true;
            }
        }

        if( !isMatched )
            aResult.Differ( "rule area.missing" );
    }

    if( before.size() != after.size() )
        aResult.Differ( "rule area.count" );
}


/// Compare two footprints, and say what is different by kind
COMPARISON compareFootprints( const FOOTPRINT& aBefore, const FOOTPRINT& aAfter, bool aIsFirstPass )
{
    COMPARISON result;
    result.m_footprints = 1;

    if( aBefore.GetLibDescription() != aAfter.GetLibDescription() )
        result.Differ( "description" );

    comparePads( aBefore, aAfter, result, aIsFirstPass );
    compareRuleAreas( aBefore, aAfter, result );

    std::vector<PRIMITIVE> artworkBefore = primitivesOf( aBefore );
    result.m_graphics += static_cast<int>( artworkBefore.size() );
    matchPrimitives( artworkBefore, primitivesOf( aAfter ), "graphic", result );

    std::vector<PRIMITIVE> textsBefore = textsOf( aBefore );
    result.m_texts += static_cast<int>( textsBefore.size() );
    matchPrimitives( textsBefore, textsOf( aAfter ), "text", result );

    // The mounting style comes from the pads, and a pad that has lost its paste layer can change it
    if( !aIsFirstPass && result.m_losses.count( "pad paste layer" ) == 0
        && aBefore.GetAttributes() != aAfter.GetAttributes() )
    {
        result.Differ( "attributes" );

        if( std::getenv( "KICTIUM_PCBLIB_VERBOSE" ) )
        {
            std::cout << "    attributes " << aBefore.GetAttributes() << " vs " << aAfter.GetAttributes() << " pads "
                      << aBefore.Pads().size() << " th " << aBefore.HasThroughHolePads() << "/"
                      << aAfter.HasThroughHolePads() << std::endl;

            for( const FOOTPRINT* side : { &aBefore, &aAfter } )
            {
                for( const PAD* pad : side->Pads() )
                {
                    std::cout << "      " << ( side == &aBefore ? "b " : "a " ) << int( pad->GetAttribute() )
                              << " shape " << int( pad->GetShape( F_Cu ) ) << " " << pad->GetSize( F_Cu ).x << "x"
                              << pad->GetSize( F_Cu ).y << " drill " << pad->GetDrillSize().x << " at "
                              << pad->GetPosition().x << "," << pad->GetPosition().y << " L "
                              << pad->GetLayerSet().FmtHex() << std::endl;
                }
            }
        }
    }

    return result;
}


wxFileName tempLibrary( const wxString& aStem )
{
    return wxFileName( wxFileName::GetTempDir(), aStem + wxS( ".PcbLib" ) );
}


/// Delete a library the test wrote, unless KICTIUM_PCBLIB_ROUNDTRIP_KEEP asks for it to be left to be looked at
void removeTemp( const wxFileName& aPath )
{
    if( !std::getenv( "KICTIUM_PCBLIB_ROUNDTRIP_KEEP" ) && aPath.FileExists() )
        wxRemoveFile( aPath.GetFullPath() );
}


std::vector<std::unique_ptr<FOOTPRINT>> loadAll( const wxString& aPath )
{
    PCB_IO_ALTIUM_DESIGNER                  plugin;
    wxArrayString                           names;
    std::vector<std::unique_ptr<FOOTPRINT>> footprints;

    plugin.FootprintEnumerate( names, aPath, false, nullptr );

    for( const wxString& name : names )
        footprints.push_back( plugin.FootprintLoad( aPath, name, false, nullptr ) );

    return footprints;
}


COMPARISON compareLibraries( const std::vector<std::unique_ptr<FOOTPRINT>>& aBefore,
                             const std::vector<std::unique_ptr<FOOTPRINT>>& aAfter, bool aIsFirstPass = false )
{
    COMPARISON result;

    if( aBefore.size() != aAfter.size() )
    {
        result.Differ( "footprint count" );
        return result;
    }

    std::map<wxString, const FOOTPRINT*> byName;

    for( const std::unique_ptr<FOOTPRINT>& footprint : aAfter )
        byName[footprint->GetFPID().GetLibItemName()] = footprint.get();

    for( const std::unique_ptr<FOOTPRINT>& footprint : aBefore )
    {
        auto found = byName.find( footprint->GetFPID().GetLibItemName() );

        if( found == byName.end() )
        {
            result.Differ( "footprint name" );
            continue;
        }

        result.Add( compareFootprints( *footprint, *found->second, aIsFirstPass ) );
    }

    return result;
}


/// Write footprints, read them back and compare
COMPARISON roundTripFootprints( const std::vector<std::unique_ptr<FOOTPRINT>>& aBefore, const wxString& aStem,
                                std::map<wxString, int>* aLosses = nullptr )
{
    std::vector<const FOOTPRINT*> toWrite;

    for( const std::unique_ptr<FOOTPRINT>& footprint : aBefore )
        toWrite.push_back( footprint.get() );

    wxFileName           output = tempLibrary( aStem );
    ALTIUM_PCBLIB_WRITER writer;

    writer.Write( output.GetFullPath(), toWrite );

    if( aLosses )
    {
        for( const auto& [reason, count] : writer.GetLosses() )
            ( *aLosses )[reason] += count;
    }

    COMPARISON result = compareLibraries( aBefore, loadAll( output.GetFullPath() ) );
    removeTemp( output );
    return result;
}


COMPARISON roundTripLibrary( const wxString& aPath, const wxString& aStem, std::map<wxString, int>* aLosses = nullptr )
{
    return roundTripFootprints( loadAll( aPath ), aStem, aLosses );
}


void report( const std::string& aTitle, const COMPARISON& aResult )
{
    std::cout << aTitle << ": " << aResult.m_footprints << " footprints, " << aResult.m_pads << " pads, "
              << aResult.m_graphics << " graphics, " << aResult.m_texts << " texts, " << aResult.DifferenceCount()
              << " differences" << std::endl;

    for( const auto& [kind, count] : aResult.m_differences )
        std::cout << "    " << kind << ": " << count << std::endl;

    for( const auto& [kind, count] : aResult.m_losses )
        std::cout << "    known loss: " << kind << ": " << count << std::endl;
}


PAD* addPad( FOOTPRINT& aFootprint, const wxString& aNumber, PAD_ATTRIB aAttribute, const VECTOR2I& aPosition,
             PAD_SHAPE aShape, const VECTOR2I& aSize )
{
    PAD* pad = new PAD( &aFootprint );
    pad->SetNumber( aNumber );
    pad->SetAttribute( aAttribute );
    pad->SetPosition( aPosition );
    pad->SetShape( PADSTACK::ALL_LAYERS, aShape );
    pad->SetSize( PADSTACK::ALL_LAYERS, aSize );

    switch( aAttribute )
    {
    case PAD_ATTRIB::PTH: pad->SetLayerSet( PAD::PTHMask() ); break;
    case PAD_ATTRIB::NPTH: pad->SetLayerSet( PAD::UnplatedHoleMask() ); break;
    default: pad->SetLayerSet( PAD::SMDMask() ); break;
    }

    aFootprint.Add( pad, ADD_MODE::APPEND );
    return pad;
}


PCB_SHAPE* addShape( FOOTPRINT& aFootprint, SHAPE_T aType, PCB_LAYER_ID aLayer, int aWidth )
{
    PCB_SHAPE* shape = new PCB_SHAPE( &aFootprint, aType );
    shape->SetLayer( aLayer );
    shape->SetStroke( STROKE_PARAMS( aWidth, LINE_STYLE::SOLID ) );
    aFootprint.Add( shape, ADD_MODE::APPEND );
    return shape;
}


PCB_TEXT* addText( FOOTPRINT& aFootprint, const wxString& aText, PCB_LAYER_ID aLayer, const VECTOR2I& aPosition,
                   int aSize, double aDegrees )
{
    PCB_TEXT* text = new PCB_TEXT( &aFootprint );
    text->SetText( aText );
    text->SetLayer( aLayer );
    text->SetTextPos( aPosition );
    text->SetTextSize( VECTOR2I( aSize, aSize ) );
    text->SetTextThickness( aSize / 8 );
    text->SetTextAngleDegrees( aDegrees );
    aFootprint.Add( text, ADD_MODE::APPEND );
    return text;
}


/// A footprint with every kind of pad and primitive the writer holds
std::unique_ptr<FOOTPRINT> makeFootprint( const wxString& aName )
{
    auto footprint = std::make_unique<FOOTPRINT>( nullptr );
    footprint->SetFPID( LIB_ID( wxEmptyString, aName ) );
    footprint->SetLibDescription( wxS( "Every pad and primitive" ) );

    const int mm = 1000000;

    // surface mount pads
    addPad( *footprint, wxS( "1" ), PAD_ATTRIB::SMD, VECTOR2I( -3 * mm, -2 * mm ), PAD_SHAPE::CIRCLE,
            VECTOR2I( 1 * mm, 1 * mm ) );
    addPad( *footprint, wxS( "2" ), PAD_ATTRIB::SMD, VECTOR2I( -1 * mm, -2 * mm ), PAD_SHAPE::RECTANGLE,
            VECTOR2I( 1200000, 800000 ) );
    addPad( *footprint, wxS( "3" ), PAD_ATTRIB::SMD, VECTOR2I( 1 * mm, -2 * mm ), PAD_SHAPE::OVAL,
            VECTOR2I( 1600000, 800000 ) )
            ->SetOrientationDegrees( 30 );

    PAD* rounded = addPad( *footprint, wxS( "4" ), PAD_ATTRIB::SMD, VECTOR2I( 3 * mm, -2 * mm ), PAD_SHAPE::ROUNDRECT,
                           VECTOR2I( 1200000, 900000 ) );
    rounded->SetRoundRectRadiusRatio( PADSTACK::ALL_LAYERS, 0.25 );
    rounded->SetLocalSolderMaskMargin( 50000 );
    rounded->SetLocalSolderPasteMargin( -30000 );
    rounded->SetPadToDieLength( 1500000 );

    PAD* octagon = addPad( *footprint, wxS( "5" ), PAD_ATTRIB::SMD, VECTOR2I( 5 * mm, -2 * mm ),
                           PAD_SHAPE::CHAMFERED_RECT, VECTOR2I( 1 * mm, 1 * mm ) );
    octagon->SetChamferRectRatio( PADSTACK::ALL_LAYERS, 0.25 );
    octagon->SetChamferPositions( PADSTACK::ALL_LAYERS, RECT_CHAMFER_ALL );

    // a pad on the back, with its mask opening closed
    PAD* back = addPad( *footprint, wxS( "6" ), PAD_ATTRIB::SMD, VECTOR2I( -3 * mm, 0 ), PAD_SHAPE::RECTANGLE,
                        VECTOR2I( 1 * mm, 1 * mm ) );
    back->SetLayerSet( PAD::SMDMask().FlipStandardLayers().reset( B_Mask ) );
    back->SetLayer( B_Cu );

    // holes: round, slotted either way, square
    PAD* round = addPad( *footprint, wxS( "7" ), PAD_ATTRIB::PTH, VECTOR2I( -1 * mm, 2 * mm ), PAD_SHAPE::CIRCLE,
                         VECTOR2I( 1600000, 1600000 ) );
    round->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
    round->SetDrillSize( VECTOR2I( 800000, 800000 ) );

    PAD* slot = addPad( *footprint, wxS( "8" ), PAD_ATTRIB::PTH, VECTOR2I( 2 * mm, 2 * mm ), PAD_SHAPE::OVAL,
                        VECTOR2I( 2400000, 1400000 ) );
    slot->SetDrillShape( PAD_DRILL_SHAPE::OBLONG );
    slot->SetDrillSize( VECTOR2I( 1600000, 700000 ) );

    PAD* upright = addPad( *footprint, wxS( "9" ), PAD_ATTRIB::PTH, VECTOR2I( 5 * mm, 2 * mm ), PAD_SHAPE::OVAL,
                           VECTOR2I( 1400000, 2400000 ) );
    upright->SetDrillShape( PAD_DRILL_SHAPE::OBLONG );
    upright->SetDrillSize( VECTOR2I( 700000, 1600000 ) );

    PAD* square = addPad( *footprint, wxS( "10" ), PAD_ATTRIB::PTH, VECTOR2I( 8 * mm, 2 * mm ), PAD_SHAPE::RECTANGLE,
                          VECTOR2I( 2 * mm, 2 * mm ) );
    square->SetDrillShape( PAD_DRILL_SHAPE::RECTANGLE );
    square->SetDrillSize( VECTOR2I( 1 * mm, 1 * mm ) );

    PAD* hole = addPad( *footprint, wxS( "" ), PAD_ATTRIB::NPTH, VECTOR2I( 8 * mm, 0 ), PAD_SHAPE::CIRCLE,
                        VECTOR2I( 3 * mm, 3 * mm ) );
    hole->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
    hole->SetDrillSize( VECTOR2I( 3 * mm, 3 * mm ) );

    // sizes that differ from layer to layer
    PAD* layered = addPad( *footprint, wxS( "11" ), PAD_ATTRIB::PTH, VECTOR2I( -6 * mm, 2 * mm ), PAD_SHAPE::CIRCLE,
                           VECTOR2I( 1600000, 1600000 ) );
    layered->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
    layered->SetDrillSize( VECTOR2I( 800000, 800000 ) );
    layered->SetPadstackMode( PADSTACK::MODE::FRONT_INNER_BACK );
    layered->SetSize( F_Cu, VECTOR2I( 1800000, 1800000 ) );
    layered->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
    layered->SetSize( PADSTACK::INNER_LAYERS, VECTOR2I( 1200000, 1200000 ) );
    layered->SetShape( PADSTACK::INNER_LAYERS, PAD_SHAPE::CIRCLE );
    layered->SetSize( B_Cu, VECTOR2I( 1500000, 1500000 ) );
    layered->SetShape( B_Cu, PAD_SHAPE::CIRCLE );

    // a size and a shape for every layer
    PAD* stacked = addPad( *footprint, wxS( "15" ), PAD_ATTRIB::PTH, VECTOR2I( 11 * mm, -2 * mm ), PAD_SHAPE::CIRCLE,
                           VECTOR2I( 1600000, 1600000 ) );
    stacked->SetDrillShape( PAD_DRILL_SHAPE::CIRCLE );
    stacked->SetDrillSize( VECTOR2I( 700000, 700000 ) );
    stacked->SetPadstackMode( PADSTACK::MODE::CUSTOM );
    stacked->SetSize( F_Cu, VECTOR2I( 1700000, 1700000 ) );
    stacked->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
    stacked->SetSize( In1_Cu, VECTOR2I( 1300000, 1100000 ) );
    stacked->SetShape( In1_Cu, PAD_SHAPE::OVAL );
    stacked->SetSize( In2_Cu, VECTOR2I( 1000000, 1000000 ) );
    stacked->SetShape( In2_Cu, PAD_SHAPE::CIRCLE );
    stacked->SetSize( B_Cu, VECTOR2I( 1500000, 1400000 ) );
    stacked->SetShape( B_Cu, PAD_SHAPE::OVAL );

    // a pad of no Altium shape, a trapezoid, becomes a region
    PAD* trapezoid = addPad( *footprint, wxS( "12" ), PAD_ATTRIB::SMD, VECTOR2I( -6 * mm, -2 * mm ),
                             PAD_SHAPE::TRAPEZOID, VECTOR2I( 2 * mm, 1 * mm ) );
    trapezoid->SetDelta( PADSTACK::ALL_LAYERS, VECTOR2I( 0, 400000 ) );

    // a custom shape: a circular anchor and a polygon around it
    PAD* custom = addPad( *footprint, wxS( "13" ), PAD_ATTRIB::SMD, VECTOR2I( -9 * mm, -2 * mm ), PAD_SHAPE::CUSTOM,
                          VECTOR2I( 500000, 500000 ) );
    custom->SetAnchorPadShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );

    SHAPE_POLY_SET star;
    star.NewOutline();

    for( const VECTOR2I& point : { VECTOR2I( -900000, -500000 ), VECTOR2I( 900000, -500000 ),
                                   VECTOR2I( 900000, 100000 ), VECTOR2I( 0, 700000 ), VECTOR2I( -900000, 100000 ) } )
    {
        star.Append( point );
    }

    custom->AddPrimitivePoly( PADSTACK::ALL_LAYERS, star, 0, true );

    // copper drawn over pad 2 with a wide line, which the reader makes a pad of its own that carries the number
    PAD* ring = addPad( *footprint, wxS( "2" ), PAD_ATTRIB::SMD, VECTOR2I( -1 * mm, -2 * mm ), PAD_SHAPE::CUSTOM,
                        VECTOR2I( 1, 1 ) );
    ring->SetAnchorPadShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
    ring->SetLayerSet( LSET( { F_Cu } ) );

    PCB_SHAPE* disc2 = new PCB_SHAPE( nullptr, SHAPE_T::CIRCLE );
    disc2->SetFilled( false );
    disc2->SetStroke( STROKE_PARAMS( 200000, LINE_STYLE::SOLID ) );
    disc2->SetCenter( VECTOR2I( 0, 0 ) );
    disc2->SetEnd( VECTOR2I( 600000, 0 ) );
    ring->AddPrimitive( PADSTACK::ALL_LAYERS, disc2 );

    // artwork
    {
        PCB_SHAPE* line = addShape( *footprint, SHAPE_T::SEGMENT, F_SilkS, 150000 );
        line->SetStart( VECTOR2I( -4 * mm, 4 * mm ) );
        line->SetEnd( VECTOR2I( 4 * mm, 4 * mm ) );
    }
    {
        PCB_SHAPE* line = addShape( *footprint, SHAPE_T::SEGMENT, B_SilkS, 200000 );
        line->SetStart( VECTOR2I( -4 * mm, 5 * mm ) );
        line->SetEnd( VECTOR2I( 4 * mm, 6 * mm ) );
    }

    PCB_SHAPE* arc = addShape( *footprint, SHAPE_T::ARC, F_SilkS, 120000 );
    arc->SetArcGeometry( VECTOR2I( 4 * mm, 0 ), VECTOR2I( 3 * mm, -1 * mm ), VECTOR2I( 2 * mm, 0 ) );

    PCB_SHAPE* longArc = addShape( *footprint, SHAPE_T::ARC, F_Fab, 100000 );
    longArc->SetArcGeometry( VECTOR2I( -2 * mm, 8 * mm ), VECTOR2I( 0, 10 * mm ), VECTOR2I( -2 * mm, 12 * mm ) );

    PCB_SHAPE* backArc = addShape( *footprint, SHAPE_T::ARC, B_CrtYd, 50000 );
    backArc->SetArcGeometry( VECTOR2I( 3 * mm, 8 * mm ), VECTOR2I( 4 * mm, 9 * mm ), VECTOR2I( 3 * mm, 10 * mm ) );

    PCB_SHAPE* circle = addShape( *footprint, SHAPE_T::CIRCLE, F_Fab, 100000 );
    circle->SetCenter( VECTOR2I( 7 * mm, 8 * mm ) );
    circle->SetEnd( VECTOR2I( 8 * mm, 8 * mm ) );

    PCB_SHAPE* disc = addShape( *footprint, SHAPE_T::CIRCLE, User_1, 0 );
    disc->SetFilled( true );
    disc->SetCenter( VECTOR2I( 10 * mm, 8 * mm ) );
    disc->SetEnd( VECTOR2I( 10500000, 8 * mm ) );

    PCB_SHAPE* courtyard = addShape( *footprint, SHAPE_T::RECTANGLE, F_CrtYd, 50000 );
    courtyard->SetStart( VECTOR2I( -10 * mm, -5 * mm ) );
    courtyard->SetEnd( VECTOR2I( 10 * mm, 5 * mm ) );

    PCB_SHAPE* block = addShape( *footprint, SHAPE_T::RECTANGLE, F_Fab, 0 );
    block->SetFilled( true );
    block->SetStart( VECTOR2I( -1 * mm, 6 * mm ) );
    block->SetEnd( VECTOR2I( 1 * mm, 7 * mm ) );

    PCB_SHAPE* polygon = addShape( *footprint, SHAPE_T::POLY, Cmts_User, 100000 );
    polygon->SetPolyPoints( { VECTOR2I( 0, 12 * mm ), VECTOR2I( 2 * mm, 12 * mm ), VECTOR2I( 1 * mm, 14 * mm ) } );
    polygon->OverrideLibPoly( polygon->GetPolyShape() ); // the shape as the footprint was drawn, which a move keeps

    PCB_SHAPE* solid = addShape( *footprint, SHAPE_T::POLY, F_SilkS, 0 );
    solid->SetFilled( true );
    solid->SetPolyPoints( { VECTOR2I( 4 * mm, 12 * mm ), VECTOR2I( 6 * mm, 12 * mm ), VECTOR2I( 6 * mm, 13 * mm ),
                            VECTOR2I( 5 * mm, 14 * mm ) } );
    solid->OverrideLibPoly( solid->GetPolyShape() );

    PCB_SHAPE* curve = addShape( *footprint, SHAPE_T::BEZIER, Dwgs_User, 100000 );
    curve->SetStart( VECTOR2I( -8 * mm, 8 * mm ) );
    curve->SetBezierC1( VECTOR2I( -7 * mm, 6 * mm ) );
    curve->SetBezierC2( VECTOR2I( -6 * mm, 10 * mm ) );
    curve->SetEnd( VECTOR2I( -5 * mm, 8 * mm ) );
    curve->RebuildBezierToSegmentsPointsList( 5000 );

    // rule areas
    {
        ZONE* both = new ZONE( footprint.get() );
        both->SetIsRuleArea( true );
        both->SetLayerSet( LSET::AllCuMask() );
        both->SetDoNotAllowVias( true );
        both->SetDoNotAllowTracks( true );
        both->SetDoNotAllowZoneFills( false );
        both->SetDoNotAllowPads( false );
        both->SetDoNotAllowFootprints( false );
        both->Outline()->NewOutline();

        for( const VECTOR2I& point : { VECTOR2I( -14 * mm, -8 * mm ), VECTOR2I( -12 * mm, -8 * mm ),
                                       VECTOR2I( -12 * mm, -6 * mm ), VECTOR2I( -14 * mm, -6 * mm ) } )
        {
            both->Outline()->Append( point );
        }

        footprint->Add( both, ADD_MODE::APPEND );

        ZONE* top = new ZONE( footprint.get() );
        top->SetIsRuleArea( true );
        top->SetLayerSet( LSET( { F_Cu } ) );
        top->SetDoNotAllowVias( false );
        top->SetDoNotAllowTracks( false );
        top->SetDoNotAllowZoneFills( true );
        top->SetDoNotAllowPads( true );
        top->SetDoNotAllowFootprints( false );
        top->Outline()->NewOutline();

        for( const VECTOR2I& point :
             { VECTOR2I( 12 * mm, -8 * mm ), VECTOR2I( 14 * mm, -8 * mm ), VECTOR2I( 13 * mm, -6 * mm ) } )
        {
            top->Outline()->Append( point );
        }

        footprint->Add( top, ADD_MODE::APPEND );
    }

    // text
    addText( *footprint, wxS( "LABEL" ), F_SilkS, VECTOR2I( 0, -4 * mm ), 1000000, 0 );
    addText( *footprint, wxS( "Turned" ), F_Fab, VECTOR2I( 6 * mm, -4 * mm ), 800000, 90 );
    addText( *footprint, wxS( "Back" ), B_SilkS, VECTOR2I( -6 * mm, -5 * mm ), 900000, 0 )->SetMirrored( true );

    PCB_TEXT* centered = addText( *footprint, wxS( "Centered" ), F_Fab, VECTOR2I( 0, 9 * mm ), 700000, 15 );
    centered->SetHorizJustify( GR_TEXT_H_ALIGN_CENTER );
    centered->SetVertJustify( GR_TEXT_V_ALIGN_CENTER );

    PCB_TEXT* lines = addText( *footprint, wxS( "Two\nlines" ), F_Fab, VECTOR2I( 12 * mm, 0 ), 800000, 0 );
    lines->SetHorizJustify( GR_TEXT_H_ALIGN_RIGHT );

    footprint->Reference().SetText( wxS( "REF**" ) );
    footprint->Reference().SetLayer( F_SilkS );
    footprint->Reference().SetTextPos( VECTOR2I( -3 * mm, -6 * mm ) );
    footprint->Reference().SetTextSize( VECTOR2I( 1 * mm, 1 * mm ) );
    footprint->Reference().SetTextThickness( 150000 );
    footprint->Reference().SetVisible( true );

    footprint->Value().SetText( aName );
    footprint->Value().SetLayer( F_Fab );
    footprint->Value().SetTextPos( VECTOR2I( 3 * mm, 6 * mm ) );
    footprint->Value().SetTextSize( VECTOR2I( 1 * mm, 1 * mm ) );
    footprint->Value().SetTextThickness( 150000 );
    footprint->Value().SetVisible( true );

    return footprint;
}


/// What the reader makes of a footprint is what the writer is asked to hold: read the synthetic footprint once so
/// the test compares what Altium can hold with itself
std::vector<std::unique_ptr<FOOTPRINT>> throughTheReader( const std::vector<std::unique_ptr<FOOTPRINT>>& aFootprints )
{
    std::vector<const FOOTPRINT*> toWrite;

    for( const std::unique_ptr<FOOTPRINT>& footprint : aFootprints )
        toWrite.push_back( footprint.get() );

    wxFileName output = tempLibrary( wxS( "kictium_pcblib_first_pass" ) );
    ALTIUM_PCBLIB_WRITER().Write( output.GetFullPath(), toWrite );

    std::vector<std::unique_ptr<FOOTPRINT>> result = loadAll( output.GetFullPath() );
    removeTemp( output );
    return result;
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumPcbLibWriter )


/// Every library of the test data: read, write, read again
BOOST_AUTO_TEST_CASE( LibrariesInTheTestData )
{
    const std::string dataPath = KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/pcblib/";

    COMPARISON total;

    for( const char* name :
         { "Tracks.v5.PcbLib", "Tracks.v6.PcbLib", "Espressif ESP32-WROOM-32.PcbLib", "GW_JTLMS1_CM.PcbLib" } )
    {
        std::map<wxString, int> losses;
        COMPARISON              result = roundTripLibrary( dataPath + name, wxS( "kictium_pcblib_data" ), &losses );

        report( name, result );

        for( const auto& [reason, count] : losses )
            std::cout << "    loss: " << reason << ": " << count << std::endl;

        BOOST_CHECK_EQUAL( result.DifferenceCount(), 0 );
        total.Add( result );
    }

    BOOST_CHECK_GT( total.m_footprints, 0 );
}


/// A footprint with every kind of pad and primitive, as KiCad makes it
BOOST_AUTO_TEST_CASE( FootprintWithEverything )
{
    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
    footprints.push_back( makeFootprint( wxS( "EVERYTHING" ) ) );

    std::vector<const FOOTPRINT*> toWrite = { footprints[0].get() };

    wxFileName           output = tempLibrary( wxS( "kictium_pcblib_everything" ) );
    ALTIUM_PCBLIB_WRITER writer;
    writer.Write( output.GetFullPath(), toWrite );

    std::vector<std::unique_ptr<FOOTPRINT>> reread = loadAll( output.GetFullPath() );
    COMPARISON                              result = compareLibraries( footprints, reread, true );

    if( std::getenv( "KICTIUM_PCBLIB_VERBOSE" ) )
    {
        for( const PAD* pad : reread[0]->Pads() )
        {
            std::cout << "      a " << std::string( pad->GetNumber().utf8_str() ) << " shape "
                      << int( pad->GetShape( F_Cu ) ) << " " << pad->GetSize( F_Cu ).x << " L "
                      << pad->GetLayerSet().FmtHex() << " at " << pad->GetPosition().x << "," << pad->GetPosition().y
                      << std::endl;
        }
    }

    report( "synthetic footprint", result );
    removeTemp( output );

    BOOST_REQUIRE_EQUAL( reread.size(), 1u );
    BOOST_CHECK_EQUAL( result.DifferenceCount(), 0 );
}


/// A footprint the reader made from a file is a fixed point: written and read again it comes back unchanged
BOOST_AUTO_TEST_CASE( SyntheticFootprintIsAFixedPointOfTheReader )
{
    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
    footprints.push_back( makeFootprint( wxS( "EVERYTHING" ) ) );

    std::vector<std::unique_ptr<FOOTPRINT>> once = throughTheReader( footprints );
    COMPARISON                              result = roundTripFootprints( once, wxS( "kictium_pcblib_fixed" ) );

    report( "second pass", result );
    BOOST_CHECK_EQUAL( result.DifferenceCount(), 0 );
}


BOOST_AUTO_TEST_CASE( NamesAltiumCannotKeyAStorageBy )
{
    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
    footprints.push_back( makeFootprint( wxS( "A name over thirty-one characters long, 0.5mm" ) ) );
    footprints.push_back( makeFootprint( wxS( "A name over thirty-one characters long, 0.6mm" ) ) );
    footprints.push_back( makeFootprint( wxS( "R/C 0402" ) ) );

    std::vector<const FOOTPRINT*> toWrite;

    for( const std::unique_ptr<FOOTPRINT>& footprint : footprints )
        toWrite.push_back( footprint.get() );

    wxFileName output = tempLibrary( wxS( "kictium_pcblib_names" ) );
    ALTIUM_PCBLIB_WRITER().Write( output.GetFullPath(), toWrite );

    std::vector<std::unique_ptr<FOOTPRINT>> reread = loadAll( output.GetFullPath() );
    removeTemp( output );

    BOOST_REQUIRE_EQUAL( reread.size(), 3u );

    std::set<wxString> names;

    for( const std::unique_ptr<FOOTPRINT>& footprint : reread )
        names.insert( footprint->GetFPID().GetLibItemName() );

    BOOST_CHECK( names.count( wxS( "A name over thirty-one characters long, 0.5mm" ) ) );
    BOOST_CHECK( names.count( wxS( "A name over thirty-one characters long, 0.6mm" ) ) );
    BOOST_CHECK( names.count( wxS( "R/C 0402" ) ) );
}


BOOST_AUTO_TEST_CASE( EveryNameShapeRoundTrips )
{
    // Over 31 characters, each forbidden character, two names that shorten to
    // the same 31 characters, and the names the file uses itself
    std::vector<wxString> names = { wxS( "A name over thirty-one characters long, 0.5mm" ),
                                    wxS( "A name over thirty-one characters long, 0.6mm" ),
                                    wxS( "Slash/Name" ),
                                    wxS( "Back\\Slash" ),
                                    wxS( "Colon:Name" ),
                                    wxS( "Bang!Name" ),
                                    wxS( "Semi;Name" ),
                                    wxS( "Library" ),
                                    wxS( "SectionKeys" ),
                                    wxS( "FileHeader" ),
                                    wxS( "R_C" ),
                                    wxS( "R/C" ) };

    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
    std::vector<const FOOTPRINT*>           toWrite;

    for( const wxString& name : names )
    {
        footprints.push_back( makeFootprint( name ) );
        toWrite.push_back( footprints.back().get() );
    }

    wxFileName output = tempLibrary( wxS( "kictium_pcblib_every_name" ) );
    BOOST_REQUIRE_NO_THROW( ALTIUM_PCBLIB_WRITER().Write( output.GetFullPath(), toWrite ) );

    std::vector<std::unique_ptr<FOOTPRINT>> reread = loadAll( output.GetFullPath() );
    removeTemp( output );

    BOOST_REQUIRE_EQUAL( reread.size(), names.size() );

    std::multiset<wxString> found;

    for( const std::unique_ptr<FOOTPRINT>& footprint : reread )
        found.insert( footprint->GetFPID().GetLibItemName() );

    // The importer makes a name a library identifier, which has no backslash or colon: that is its doing, not the
    // writer's, and Altium itself compares names without regard to case, so none of these differ by case alone
    for( const wxString& name : names )
    {
        wxString expected = EscapeString( name, CTX_LIBID );

        BOOST_CHECK_MESSAGE( found.count( expected ) == 1, "name came back once: " << name.ToStdString() );
    }
}


BOOST_AUTO_TEST_CASE( EmptyNamesAreStillWritten )
{
    // A footprint with no name cannot be asked for by name, but it must not stop the library being written
    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
    footprints.push_back( makeFootprint( wxS( "" ) ) );
    footprints.push_back( makeFootprint( wxS( "Named" ) ) );

    std::vector<const FOOTPRINT*> toWrite;

    for( const std::unique_ptr<FOOTPRINT>& footprint : footprints )
        toWrite.push_back( footprint.get() );

    wxFileName output = tempLibrary( wxS( "kictium_pcblib_empty_names" ) );
    BOOST_CHECK_NO_THROW( ALTIUM_PCBLIB_WRITER().Write( output.GetFullPath(), toWrite ) );

    wxArrayString names;
    PCB_IO_ALTIUM_DESIGNER().FootprintEnumerate( names, output.GetFullPath(), false, nullptr );
    removeTemp( output );

    BOOST_CHECK( names.Index( wxS( "Named" ) ) != wxNOT_FOUND );
}


BOOST_AUTO_TEST_CASE( PluginSavesAndDeletesFootprints )
{
    wxFileName path = tempLibrary( wxS( "kictium_pcblib_plugin" ) );

    if( path.FileExists() )
        wxRemoveFile( path.GetFullPath() );

    PCB_IO_ALTIUM_DESIGNER plugin;

    BOOST_CHECK( plugin.IsLibraryWritable( path.GetFullPath() ) );
    BOOST_CHECK( !plugin.IsLibraryWritable( wxS( "something.IntLib" ) ) );
    BOOST_CHECK( !plugin.IsLibraryWritable( wxS( "something.PcbDoc" ) ) );

    std::unique_ptr<FOOTPRINT> first = makeFootprint( wxS( "First" ) );
    std::unique_ptr<FOOTPRINT> second = makeFootprint( wxS( "Second" ) );

    plugin.FootprintSave( path.GetFullPath(), first.get() );
    plugin.FootprintSave( path.GetFullPath(), second.get() );

    {
        PCB_IO_ALTIUM_DESIGNER other;
        wxArrayString          names;
        other.FootprintEnumerate( names, path.GetFullPath(), false );
        BOOST_CHECK_EQUAL( names.size(), 2u );
    }

    // replacing a footprint keeps the library the same size
    first->SetLibDescription( wxS( "Changed" ) );
    plugin.FootprintSave( path.GetFullPath(), first.get() );
    plugin.FootprintDelete( path.GetFullPath(), wxS( "Second" ) );

    {
        PCB_IO_ALTIUM_DESIGNER other;
        wxArrayString          names;
        other.FootprintEnumerate( names, path.GetFullPath(), false );
        BOOST_REQUIRE_EQUAL( names.size(), 1u );
        BOOST_CHECK_EQUAL( other.FootprintLoad( path.GetFullPath(), wxS( "First" ) )->GetLibDescription(),
                           wxS( "Changed" ) );
    }

    BOOST_CHECK_THROW( plugin.FootprintDelete( path.GetFullPath(), wxS( "Absent" ) ), IO_ERROR );
    BOOST_CHECK_THROW( plugin.FootprintSave( wxS( "library.IntLib" ), first.get() ), IO_ERROR );
    removeTemp( path );
}


/**
 * The same round trip over every library in the directory named by KICTIUM_PCBLIB_ROUNDTRIP_DIR, for libraries that
 * are not in the repository. Prints totals, the differences by kind and what the writer left out, and no names.
 */
BOOST_AUTO_TEST_CASE( LibrariesInADirectory )
{
    const char* directory = std::getenv( "KICTIUM_PCBLIB_ROUNDTRIP_DIR" );

    if( !directory )
        return;

    wxArrayString files;
    wxDir::GetAllFiles( wxString::FromUTF8( directory ), &files, wxS( "*.PcbLib" ), wxDIR_FILES | wxDIR_DIRS );
    files.Sort();

    COMPARISON              total;
    std::map<wxString, int> losses;
    int                     libraries = 0;
    int                     unreadable = 0;
    int                     unwritable = 0;
    std::string             countsByLibrary;

    for( const wxString& file : files )
    {
        COMPARISON result;

        try
        {
            result = roundTripLibrary( file, wxS( "kictium_pcblib_dir" ), &losses );
        }
        catch( const IO_ERROR& error )
        {
            unreadable++;
            std::cout << "not round-tripped: " << std::string( error.What().utf8_str() ).substr( 0, 60 ) << std::endl;
            continue;
        }
        catch( const std::exception& )
        {
            unwritable++;
            continue;
        }

        libraries++;
        total.Add( result );
        countsByLibrary += std::to_string( libraries ) + ":" + std::to_string( result.DifferenceCount() ) + " ";
    }

    std::cout << "directory run: " << files.size() << " files, " << libraries << " round-tripped, " << unreadable
              << " not read, " << unwritable << " not written" << std::endl;
    std::cout << "differences per round-tripped library: " << countsByLibrary << std::endl;
    report( "total", total );

    for( const auto& [reason, count] : losses )
        std::cout << "    left out: " << reason << ": " << count << std::endl;

    BOOST_CHECK_EQUAL( unwritable, 0 );
}


namespace
{

std::vector<uint8_t> streamOf( const ALTIUM_COMPOUND_FILE& aFile, const std::vector<std::string>& aPath )
{
    const CFB::COMPOUND_FILE_ENTRY* entry = aFile.FindStream( aPath );

    if( !entry )
        return {};

    ALTIUM_BINARY_PARSER parser( aFile, entry );
    std::vector<uint8_t> data;

    while( parser.GetRemainingBytes() > 0 )
        data.push_back( parser.Read<uint8_t>() );

    return data;
}


uint32_t u32At( const std::vector<uint8_t>& aBytes, size_t aOffset )
{
    uint32_t value = 0;

    if( aOffset + 4 <= aBytes.size() )
        std::memcpy( &value, aBytes.data() + aOffset, 4 );

    return value;
}

} // namespace


/// Altium Designer 21.7.2 reported the first libraries written without these as corrupted, and every library of its
/// own writing has them: these streams, a file header whose second length is the length of the text and not of the block, a
/// layer stack in the library's own record, and a list of the pad identities in each footprint that has pads
BOOST_AUTO_TEST_CASE( LibraryHasWhatAltiumsOwnLibrariesHave )
{
    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
    footprints.push_back( makeFootprint( wxS( "EVERYTHING" ) ) );

    std::vector<uint8_t> buffer = ALTIUM_PCBLIB_WRITER().Serialize( { footprints[0].get() } );
    ALTIUM_COMPOUND_FILE file( buffer.data(), buffer.size() );

    for( const std::vector<std::string>& path :
         std::vector<std::vector<std::string>>{ { "FileVersionInfo", "Header" },
                                                { "FileVersionInfo", "Data" },
                                                { "Library", "Header" },
                                                { "Library", "Data" },
                                                { "Library", "EmbeddedFonts" },
                                                { "Library", "Models", "Header" },
                                                { "Library", "Models", "Data" },
                                                { "Library", "ModelsNoEmbed", "Header" },
                                                { "Library", "ModelsNoEmbed", "Data" },
                                                { "Library", "Textures", "Header" },
                                                { "Library", "Textures", "Data" },
                                                { "Library", "ComponentParamsTOC", "Header" },
                                                { "Library", "ComponentParamsTOC", "Data" } } )
    {
        BOOST_CHECK_MESSAGE( file.FindStream( path ) != nullptr, "missing stream " << path.back() );
    }

    // FileHeader: the length of the title, the title's own length byte and the title, the version as a double, then
    // the length of the library's identifier, its length byte and the identifier
    const std::vector<uint8_t> header = streamOf( file, { "FileHeader" } );
    BOOST_REQUIRE_GT( header.size(), 40u );
    BOOST_CHECK_EQUAL( u32At( header, 0 ), header[4] );

    const size_t identifierAt = 4 + 1 + header[4] + 8;
    BOOST_CHECK_EQUAL( u32At( header, identifierAt ), header[identifierAt + 4] );
    BOOST_CHECK_EQUAL( header.size(), identifierAt + 5 + header[identifierAt + 4] );

    // The library's record holds the layer stack
    const std::vector<uint8_t> library = streamOf( file, { "Library", "Data" } );
    const std::string          text( library.begin(), library.end() );
    BOOST_CHECK( text.find( "|V9_STACK_LAYER0_NAME=" ) != std::string::npos );
    BOOST_CHECK( text.find( "|LAYER_V8_0NAME=" ) != std::string::npos );
    BOOST_CHECK( text.find( "|RECORD=Board" ) != std::string::npos );

    // One identity for each pad
    const std::vector<uint8_t> count = streamOf( file, { "EVERYTHING", "UniqueIDPrimitiveInformation", "Header" } );
    BOOST_REQUIRE_EQUAL( count.size(), 4u );
    BOOST_CHECK_EQUAL( u32At( count, 0 ), footprints[0]->Pads().size() );

    const std::vector<uint8_t> identities = streamOf( file, { "EVERYTHING", "UniqueIDPrimitiveInformation", "Data" } );
    const std::string          identityText( identities.begin(), identities.end() );
    size_t                     found = 0;

    for( size_t at = identityText.find( "|PRIMITIVEOBJECTID=Pad|UNIQUEID=" ); at != std::string::npos;
         at = identityText.find( "|PRIMITIVEOBJECTID=Pad|UNIQUEID=", at + 1 ) )
        found++;

    BOOST_CHECK_EQUAL( found, footprints[0]->Pads().size() );
}


/// The identifier in a library's FileHeader
static std::string libraryIdentifierOf( const std::vector<const FOOTPRINT*>& aFootprints )
{
    std::vector<uint8_t>       buffer = ALTIUM_PCBLIB_WRITER().Serialize( aFootprints );
    ALTIUM_COMPOUND_FILE       file( buffer.data(), buffer.size() );
    const std::vector<uint8_t> header = streamOf( file, { "FileHeader" } );
    const size_t               identifierAt = 4 + 1 + header[4] + 8;

    BOOST_REQUIRE_EQUAL( header.size(), identifierAt + 5 + header[identifierAt + 4] );
    return std::string( header.begin() + identifierAt + 5, header.end() );
}


/// Altium gives a library it opens a new identifier, and marks it modified, when a library already open has the same
/// one. Every library was written with one fixed identifier, so a second library of ours opened beside the first
/// opened modified (#983). Each library now has its own, made from its footprints: the same footprints give the same
/// identifier, any other footprint, or the same name drawn otherwise, a different one.
BOOST_AUTO_TEST_CASE( EachLibraryHasItsOwnIdentifier )
{
    std::unique_ptr<FOOTPRINT> first = makeFootprint( wxS( "FIRST" ) );
    std::unique_ptr<FOOTPRINT> second = makeFootprint( wxS( "SECOND" ) );
    std::unique_ptr<FOOTPRINT> redrawn = makeFootprint( wxS( "FIRST" ) );
    redrawn->Pads().front()->SetPosition( VECTOR2I( 0, 0 ) );

    const std::string ofFirst = libraryIdentifierOf( { first.get() } );

    BOOST_CHECK_EQUAL( ofFirst.size(), 8u );
    BOOST_CHECK( std::all_of( ofFirst.begin(), ofFirst.end(),
                              []( char aCharacter )
                              {
                                  return aCharacter >= 'A' && aCharacter <= 'Z';
                              } ) );

    BOOST_CHECK_EQUAL( libraryIdentifierOf( { first.get() } ), ofFirst );

    const std::set<std::string> identifiers = { ofFirst, libraryIdentifierOf( { second.get() } ),
                                                libraryIdentifierOf( { redrawn.get() } ),
                                                libraryIdentifierOf( { first.get(), second.get() } ) };
    BOOST_CHECK_EQUAL( identifiers.size(), 4u );
}


/// A footprint placed on a board is written as it was drawn: about its own origin and not turned, whatever the board
/// does with it, so the library of a board has the same footprint as the library it came from
BOOST_AUTO_TEST_CASE( PlacedFootprintIsWrittenAboutItsOwnOrigin )
{
    std::unique_ptr<FOOTPRINT> drawn = makeFootprint( wxS( "PLACED" ) );
    std::unique_ptr<FOOTPRINT> placed = makeFootprint( wxS( "PLACED" ) );

    const int mm = 1000000;
    placed->SetOrientation( ANGLE_90 );
    placed->SetPosition( VECTOR2I( 120 * mm, 90 * mm ) );

    BOOST_REQUIRE( placed->GetPosition() != drawn->GetPosition() );

    std::vector<uint8_t> drawnBytes = ALTIUM_PCBLIB_WRITER().Serialize( { drawn.get() } );
    std::vector<uint8_t> placedBytes = ALTIUM_PCBLIB_WRITER().Serialize( { placed.get() } );

    ALTIUM_COMPOUND_FILE drawnLibrary( drawnBytes.data(), drawnBytes.size() );
    ALTIUM_COMPOUND_FILE placedLibrary( placedBytes.data(), placedBytes.size() );

    const std::vector<uint8_t> drawnData = streamOf( drawnLibrary, { "PLACED", "Data" } );
    const std::vector<uint8_t> placedData = streamOf( placedLibrary, { "PLACED", "Data" } );

    BOOST_REQUIRE_GT( drawnData.size(), 100u );
    BOOST_CHECK_EQUAL( placedData.size(), drawnData.size() );
    BOOST_CHECK( placedData == drawnData );

    // and the footprint on the board is left where it was
    BOOST_CHECK_EQUAL( placed->GetPosition().x, 120 * mm );
}


/// A free pad is a primitive of the board, which the board document writes without a component, and so it is no
/// footprint of the board's library; the other footprints are there once each by name
BOOST_AUTO_TEST_CASE( LibraryOfABoardHasNoFreePads )
{
    BOARD board;

    auto addFootprint = [&]( const wxString& aName, const wxString& aReference, bool aIsBoardOnly )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( wxEmptyString, aName ) );
        footprint->SetReference( aReference );

        if( aIsBoardOnly )
            footprint->SetAttributes( FP_BOARD_ONLY );

        addPad( *footprint, wxS( "1" ), PAD_ATTRIB::PTH, VECTOR2I( 0, 0 ), PAD_SHAPE::CIRCLE,
                VECTOR2I( 1000000, 1000000 ) );
        board.Add( footprint );
    };

    addFootprint( wxEmptyString, wxEmptyString, true ); // a free pad
    addFootprint( wxEmptyString, wxEmptyString, true ); // another
    addFootprint( wxS( "RES" ), wxS( "R1" ), false );
    addFootprint( wxS( "res" ), wxS( "R2" ), false ); // the same name
    addFootprint( wxS( "CAP" ), wxS( "C1" ), false );

    std::vector<const FOOTPRINT*> library = ALTIUM_PCBLIB_WRITER::FootprintsOfBoard( board );

    BOOST_REQUIRE_EQUAL( library.size(), 2u );

    std::set<wxString> names;

    for( const FOOTPRINT* footprint : library )
        names.insert( footprint->GetFPID().GetLibItemName().wx_str().Upper() );

    BOOST_CHECK( names == std::set<wxString>( { wxS( "RES" ), wxS( "CAP" ) } ) );
}


/// A footprint with a designator is never left out of the library, whatever it is marked: a board only footprint (a
/// holder the schematic does not have) and one with a name of one character or an odd one among them
BOOST_AUTO_TEST_CASE( LibraryOfABoardKeepsEveryFootprintWithADesignator )
{
    BOARD board;

    auto addFootprint = [&]( const wxString& aName, const wxString& aReference, bool aIsBoardOnly )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( wxS( "lib" ), aName ) );
        footprint->SetReference( aReference );

        if( aIsBoardOnly )
            footprint->SetAttributes( FP_BOARD_ONLY );

        addPad( *footprint, wxS( "1" ), PAD_ATTRIB::PTH, VECTOR2I( 0, 0 ), PAD_SHAPE::CIRCLE,
                VECTOR2I( 1000000, 1000000 ) );
        board.Add( footprint );
    };

    addFootprint( wxS( "HOLDER_20MM" ), wxS( "FSH1" ), true ); // board only, with a designator
    addFootprint( wxS( "R" ), wxS( "R1" ), false );
    addFootprint( wxS( "~" ), wxS( "TP1" ), true );
    addFootprint( wxS( "HOLDER_20MM" ), wxEmptyString, true ); // a free pad that shares the name: not a footprint

    std::set<wxString> names;

    for( const FOOTPRINT* footprint : ALTIUM_PCBLIB_WRITER::FootprintsOfBoard( board ) )
        names.insert( footprint->GetFPID().GetLibItemName().wx_str() );

    BOOST_CHECK( names == std::set<wxString>( { wxS( "HOLDER_20MM" ), wxS( "R" ), wxS( "~" ) } ) );
}


/// A footprint's embedded 3D model is written in the library, with the body that places it
BOOST_AUTO_TEST_CASE( LibraryEmbedsTheModelsOfItsFootprints )
{
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "WITH_MODEL" ) );

    const std::string content = "ISO-10303-21;\nHEADER;\nENDSEC;\nEND-ISO-10303-21;\n";

    auto embedded = std::make_shared<EMBEDDED_FILES::EMBEDDED_FILE>();
    embedded->name = wxS( "body.step" );
    embedded->type = EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::MODEL;
    embedded->decompressedData.assign( content.begin(), content.end() );
    embedded->is_valid = true;
    EMBEDDED_FILES::CompressAndEncode( *embedded );
    footprint->GetEmbeddedFiles()->AddFile( embedded );

    FP_3DMODEL model;
    model.m_Filename = wxS( "kicad-embed://body.step" );
    footprint->Add3DModel( &model );

    std::unique_ptr<FOOTPRINT> without = makeFootprint( wxS( "WITH_MODEL" ) );

    std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
    std::vector<uint8_t> plainBytes = ALTIUM_PCBLIB_WRITER().Serialize( { without.get() } );
    ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );
    ALTIUM_COMPOUND_FILE plain( plainBytes.data(), plainBytes.size() );

    BOOST_CHECK_EQUAL( u32At( streamOf( library, { "Library", "Models", "Header" } ), 0 ), 1u );
    BOOST_CHECK( library.FindStream( { "Library", "Models", "0" } ) != nullptr );
    BOOST_CHECK( plain.FindStream( { "Library", "Models", "0" } ) == nullptr );

    // One more record in the footprint, the body, which is a record of kind 12
    BOOST_CHECK_EQUAL( u32At( streamOf( library, { "WITH_MODEL", "Header" } ), 0 ),
                       u32At( streamOf( plain, { "WITH_MODEL", "Header" } ), 0 ) + 1 );
    BOOST_CHECK_GT( streamOf( library, { "WITH_MODEL", "Data" } ).size(),
                    streamOf( plain, { "WITH_MODEL", "Data" } ).size() );
}


/// The angles of the library's text records, in the order they are written: text placed on a board to read well where
/// the footprint stands can be upside down in the footprint's own frame, and Altium draws it upside down
static std::vector<double> textAnglesOf( const std::vector<uint8_t>& aData )
{
    std::vector<double> angles;
    size_t              at = 4 + u32At( aData, 0 );

    while( at < aData.size() )
    {
        const uint8_t type = aData[at++];
        const int     blocks = type == 2 ? 6 : type == 5 ? 2 : 1;

        for( int block = 0; block < blocks; block++ )
        {
            const uint32_t length = u32At( aData, at );

            if( type == 5 && block == 0 )
            {
                double angle = 0;
                std::memcpy( &angle, aData.data() + at + 4 + 27, sizeof( angle ) );
                angles.push_back( angle );
            }

            at += 4 + length;
        }
    }

    return angles;
}


/// Where the last text record of a footprint's data has the center of its box: the box starts at the anchor and runs
/// along the string's rotation for its width and across it for its height, in Altium's units and its y up
static VECTOR2D lastTextCenter( const std::vector<uint8_t>& aData, double& aHeight )
{
    size_t   at = 4 + u32At( aData, 0 );
    VECTOR2D center;

    while( at < aData.size() )
    {
        const uint8_t type = aData[at++];
        const int     blocks = type == 2 ? 6 : type == 5 ? 2 : 1;

        for( int block = 0; block < blocks; block++ )
        {
            const uint32_t length = u32At( aData, at );

            if( type == 5 && block == 0 )
            {
                const uint8_t* record = aData.data() + at + 4;
                double         angle = 0;
                std::memcpy( &angle, record + 27, sizeof( angle ) );

                const double x = static_cast<int32_t>( u32At( aData, at + 4 + 13 ) );
                const double y = static_cast<int32_t>( u32At( aData, at + 4 + 17 ) );
                const double width = static_cast<int32_t>( u32At( aData, at + 4 + 124 ) );
                aHeight = static_cast<int32_t>( u32At( aData, at + 4 + 128 ) );

                const double radians = angle * M_PI / 180.0;
                center = VECTOR2D( x + std::cos( radians ) * width / 2 - std::sin( radians ) * aHeight / 2,
                                   y + std::sin( radians ) * width / 2 + std::cos( radians ) * aHeight / 2 );
            }

            at += 4 + length;
        }
    }

    return center;
}


/// The half turn of a designator leaves the box of the string where it was: a text turned to 180 degrees and the same
/// text at 0 are mirror images of each other about the anchor, whichever way the string is written. This is the
/// library's own turn, of a text not kept upright: one kept upright KiCad itself turns about its anchor
BOOST_AUTO_TEST_CASE( HalfTurnOfADesignatorKeepsItsBox )
{
    const int mm = 1000000;

    auto centerAt = [&]( double aDegrees, double& aHeight )
    {
        std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "BOXED" ) );
        footprint->Reference().SetText( wxS( "R1" ) );
        footprint->Value().SetVisible( false );
        footprint->Reference().SetTextAngleDegrees( aDegrees );
        footprint->Reference().SetKeepUpright( false );
        footprint->Reference().SetTextPos( VECTOR2I( 2 * mm, -5 * mm ) );
        footprint->Reference().SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        footprint->Reference().SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        footprint->Reference().SetVisible( true );
        footprint->Reference().SetLayer( F_SilkS );

        std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
        ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );
        return lastTextCenter( streamOf( library, { "BOXED", "Data" } ), aHeight );
    };

    double   height = 0;
    VECTOR2D upright = centerAt( 0, height );
    VECTOR2D turned = centerAt( 180, height );
    VECTOR2D quarter = centerAt( 270, height );
    VECTOR2D quarterOpposite = centerAt( 90, height );

    // Altium's units are 2.54 nm; the anchor is at (2, 5) mm with y up
    const VECTOR2D anchor( 2 * mm / 2.54, 5 * mm / 2.54 );

    BOOST_REQUIRE_GT( height, 1000 );
    BOOST_CHECK_SMALL( upright.x + turned.x - 2 * anchor.x, 0.3 * height );
    BOOST_CHECK_SMALL( upright.y + turned.y - 2 * anchor.y, 0.3 * height );
    BOOST_CHECK_SMALL( quarter.x + quarterOpposite.x - 2 * anchor.x, 0.3 * height );
    BOOST_CHECK_SMALL( quarter.y + quarterOpposite.y - 2 * anchor.y, 0.3 * height );
}


BOOST_AUTO_TEST_CASE( LibraryDesignatorReadsTheRightWayUp )
{
    const int mm = 1000000;

    for( const auto& [boardDegrees, libraryDegrees] :
         std::vector<std::pair<double, double>>{ { 0, 0 }, { 90, 90 }, { 180, 0 }, { 270, 90 }, { 135, 315 } } )
    {
        std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "UPRIGHT" ) );
        footprint->Reference().SetText( wxS( "R1" ) );
        footprint->Value().SetVisible( false );
        footprint->Reference().SetTextAngleDegrees( boardDegrees );
        footprint->Reference().SetTextPos( VECTOR2I( 2 * mm, -5 * mm ) );
        footprint->Reference().SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        footprint->Reference().SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        footprint->Reference().SetVisible( true );
        footprint->Reference().SetLayer( F_SilkS );

        std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
        ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );
        std::vector<double>  angles = textAnglesOf( streamOf( library, { "UPRIGHT", "Data" } ) );

        // The designator is written after the texts of the footprint, and the comment is not written, being hidden
        BOOST_REQUIRE( !angles.empty() );

        const double written = angles.back();
        BOOST_CHECK_MESSAGE( std::abs( written - libraryDegrees ) < 1e-6,
                             "designator at " << boardDegrees << " written at " << written << ", expected "
                                              << libraryDegrees );
    }
}


/// A footprint with one text on the top silkscreen at \a aDegrees and nothing else written but its designator
static std::unique_ptr<FOOTPRINT> footprintWithText( const wxString& aName, double aDegrees, bool aKeepUpright )
{
    const int mm = 1000000;

    auto footprint = std::make_unique<FOOTPRINT>( nullptr );
    footprint->SetFPID( LIB_ID( wxEmptyString, aName ) );
    footprint->Reference().SetText( wxS( "U1" ) );
    footprint->Reference().SetVisible( false );
    footprint->Value().SetVisible( false );
    addPad( *footprint, wxS( "1" ), PAD_ATTRIB::SMD, VECTOR2I( 0, 0 ), PAD_SHAPE::RECTANGLE, VECTOR2I( mm, mm ) );

    auto text = std::make_unique<PCB_TEXT>( footprint.get() );
    text->SetText( wxS( "TOP" ) );
    text->SetLayer( F_SilkS );
    text->SetTextSize( VECTOR2I( mm, mm ) );
    text->SetTextPos( VECTOR2I( 2 * mm, -3 * mm ) );
    text->SetTextAngleDegrees( aDegrees );
    text->SetKeepUpright( aKeepUpright );
    footprint->Add( text.release() );
    return footprint;
}


/// The drawn angle of the footprint's first text that reads "TOP"
static double drawnAngleOfTop( const FOOTPRINT& aFootprint )
{
    for( BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() == PCB_TEXT_T && static_cast<PCB_TEXT*>( item )->GetText() == wxS( "TOP" ) )
            return EDA_ANGLE( static_cast<PCB_TEXT*>( item )->GetDrawRotation() ).Normalize().AsDegrees();
    }

    BOOST_FAIL( "no text TOP" );
    return 0;
}


/// KiCad draws a footprint's text that keeps upright (the default) turned half a turn where it would read upside down;
/// Altium has no such property, so the record carries the angle KiCad draws, and the text keeps it when read back
/// (#943)
BOOST_AUTO_TEST_CASE( FootprintTextKeptUprightIsWrittenAsDrawn )
{
    for( const auto& [degrees, keepUpright, expected] :
         std::vector<std::tuple<double, bool, double>>{ { 0, true, 0 },
                                                        { 90, true, 90 },
                                                        { 180, true, 0 },
                                                        { 270, true, 90 },
                                                        { 135, true, 315 },
                                                        { 180, false, 180 },
                                                        { 270, false, 270 } } )
    {
        std::unique_ptr<FOOTPRINT> footprint = footprintWithText( wxS( "TEXT_ANGLE" ), degrees, keepUpright );
        BOOST_REQUIRE_SMALL( drawnAngleOfTop( *footprint ) - expected, 1e-6 );

        std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
        ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );
        std::vector<double>  angles = textAnglesOf( streamOf( library, { "TEXT_ANGLE", "Data" } ) );

        BOOST_REQUIRE( !angles.empty() );
        BOOST_CHECK_MESSAGE( std::abs( angles.front() - expected ) < 1e-6,
                             "text at " << degrees << ( keepUpright ? " kept upright" : "" ) << " written at "
                                        << angles.front() << ", drawn at " << expected );

        // Read back, the text is drawn where it was: the reader's texts do not keep upright
        std::vector<const FOOTPRINT*> toWrite = { footprint.get() };
        wxFileName                    output = tempLibrary( wxS( "kictium_pcblib_upright" ) );
        ALTIUM_PCBLIB_WRITER().Write( output.GetFullPath(), toWrite );

        std::vector<std::unique_ptr<FOOTPRINT>> reread = loadAll( output.GetFullPath() );
        removeTemp( output );

        BOOST_REQUIRE_EQUAL( reread.size(), 1u );
        BOOST_CHECK_MESSAGE( std::abs( drawnAngleOfTop( *reread[0] ) - expected ) < 1e-6,
                             "text at " << degrees << " read back drawn at " << drawnAngleOfTop( *reread[0] )
                                        << ", expected " << expected );
    }
}


/// The outlines of the footprint's 3D bodies (records of kind 12), in Altium's units with y up
static std::vector<std::vector<VECTOR2D>> bodyOutlinesOf( const std::vector<uint8_t>& aData )
{
    std::vector<std::vector<VECTOR2D>> outlines;
    size_t                             at = 4 + u32At( aData, 0 );

    while( at < aData.size() )
    {
        const uint8_t type = aData[at++];
        const int     blocks = type == 2 ? 6 : type == 5 ? 2 : 1;

        for( int block = 0; block < blocks; block++ )
        {
            const uint32_t length = u32At( aData, at );

            if( type == 12 && block == 0 )
            {
                // the common header (13 bytes) and 5 of zero, the property block, a count and the points
                size_t         p = at + 4 + 13 + 5;
                const uint32_t properties = u32At( aData, p );
                p += 4 + properties;
                const uint32_t count = u32At( aData, p );
                p += 4;

                std::vector<VECTOR2D> outline;

                for( uint32_t i = 0; i < count; i++, p += 16 )
                {
                    double x = 0, y = 0;
                    std::memcpy( &x, aData.data() + p, sizeof( x ) );
                    std::memcpy( &y, aData.data() + p + 8, sizeof( y ) );
                    outline.emplace_back( x, y );
                }

                outlines.push_back( outline );
            }

            at += 4 + length;
        }
    }

    return outlines;
}


/// A footprint with a linked model, so that it is written with one 3D body
static std::unique_ptr<FOOTPRINT> footprintWithModel( const wxString& aName )
{
    std::unique_ptr<FOOTPRINT> footprint = footprintWithText( aName, 0, true );
    FP_3DMODEL                 model;
    model.m_Filename = wxS( "${KICAD9_3DMODEL_DIR}/Package/Body.step" );
    footprint->Add3DModel( &model );
    return footprint;
}


/// The bytes of a stream as text, to look for a property in
static std::string textOf( const std::vector<uint8_t>& aBytes )
{
    return std::string( aBytes.begin(), aBytes.end() );
}


/// Altium lists every model of a library in Library/Models, a linked one with its file's data beside it: a model
/// whose file is not found has none to put there. A body that links a model the library does not list opens in Altium
/// already marked modified, and the first save drops every MODEL key (#968): the body is written as an extruded outline
/// with no link, and the report says so
BOOST_AUTO_TEST_CASE( LinkedModelIsLeftOutOfTheLibraryAndReported )
{
    std::unique_ptr<FOOTPRINT> footprint = footprintWithModel( wxS( "LINKED" ) );

    ALTIUM_PCBLIB_WRITER writer;
    std::vector<uint8_t> bytes = writer.Serialize( { footprint.get() } );
    ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );

    const std::string data = textOf( streamOf( library, { "LINKED", "Data" } ) );

    // The body is still there, with its outline, but names no model
    BOOST_CHECK( data.find( "|MODELID=" ) != std::string::npos );
    BOOST_CHECK( data.find( "|MODEL.EMBED=FALSE|MODEL.NAME=|MODEL.2D.X=" ) != std::string::npos );
    BOOST_CHECK( data.find( "|MODEL.MODELTYPE=0|MODEL.EXTRUDED.MINZ=0mil|MODEL.EXTRUDED.MAXZ=" ) != std::string::npos );
    BOOST_CHECK( data.find( "Body.step" ) == std::string::npos );
    BOOST_CHECK( data.find( "MODEL.MODELSOURCE" ) == std::string::npos );
    BOOST_CHECK_EQUAL( bodyOutlinesOf( streamOf( library, { "LINKED", "Data" } ) ).size(), 1u );

    // No model is listed, as before, and the loss is reported once
    BOOST_CHECK_EQUAL( u32At( streamOf( library, { "Library", "Models", "Header" } ), 0 ), 0u );
    BOOST_CHECK_EQUAL( u32At( streamOf( library, { "Library", "ModelsNoEmbed", "Header" } ), 0 ), 0u );

    const auto loss = writer.GetLosses().find( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) );
    BOOST_REQUIRE( loss != writer.GetLosses().end() );
    BOOST_CHECK_EQUAL( loss->second, 1 );
}


/// A model that several footprints link and that is not found is reported once, as on a board (#1184)
BOOST_AUTO_TEST_CASE( ModelNotFoundIsReportedOnceForAllItsFootprints )
{
    std::unique_ptr<FOOTPRINT> first = footprintWithModel( wxS( "FIRST" ) );
    std::unique_ptr<FOOTPRINT> second = footprintWithModel( wxS( "SECOND" ) );

    ALTIUM_PCBLIB_WRITER writer;
    writer.Serialize( { first.get(), second.get() } );

    const auto loss = writer.GetLosses().find( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) );
    BOOST_REQUIRE( loss != writer.GetLosses().end() );
    BOOST_CHECK_EQUAL( loss->second, 1 );
}


/// A file in the temporary directory that is removed with the object
struct TEMPORARY_MODEL_FILE
{
    TEMPORARY_MODEL_FILE( const wxString& aName, const std::string& aContent ) :
            m_path( wxFileName( wxFileName::GetTempDir(), aName ).GetFullPath() )
    {
        std::ofstream file( m_path.fn_str(), std::ios::binary );
        file << aContent;
    }

    ~TEMPORARY_MODEL_FILE() { wxRemoveFile( m_path ); }

    wxString m_path;
};


/// A footprint's linked model whose STEP file is on disk is embedded in the library as a model of the footprint's own
/// would be: listed in Library/Models with the file's bytes, MODEL.EMBED=TRUE, and not reported (#968)
BOOST_AUTO_TEST_CASE( LinkedModelWhoseFileExistsIsEmbedded )
{
    const std::string          content = "ISO-10303-21;\nHEADER;\nENDSEC;\nDATA;\nENDSEC;\nEND-ISO-10303-21;\n";
    TEMPORARY_MODEL_FILE       step( wxS( "kictium_968_linked.step" ), content );
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "ON_DISK" ) );

    FP_3DMODEL model;
    model.m_Filename = step.m_path;
    footprint->Add3DModel( &model );

    ALTIUM_PCBLIB_WRITER writer;
    std::vector<uint8_t> bytes = writer.Serialize( { footprint.get() } );
    ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );

    const std::string data = textOf( streamOf( library, { "ON_DISK", "Data" } ) );
    BOOST_CHECK( data.find( "|MODEL.EMBED=TRUE|MODEL.NAME=kictium_968_linked.step|" ) != std::string::npos );
    BOOST_CHECK( data.find( "|MODEL.MODELTYPE=1|" ) != std::string::npos );

    BOOST_CHECK_EQUAL( u32At( streamOf( library, { "Library", "Models", "Header" } ), 0 ), 1u );
    BOOST_CHECK( streamOf( library, { "Library", "Models", "0" } )
                 == ALTIUM_WRITING::zlibCompress( content.data(), content.size() ) );
    BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) ),
                       0u );
}


/// Altium takes STEP, not VRML: a model named as a .wrl embeds the .step of the same name beside it, and with none
/// the model is left out and reported
BOOST_AUTO_TEST_CASE( WrlModelEmbedsItsStepSibling )
{
    const std::string    content = "ISO-10303-21;\nHEADER;\nENDSEC;\nDATA;\nENDSEC;\nEND-ISO-10303-21;\n";
    TEMPORARY_MODEL_FILE sibling( wxS( "kictium_968_both.step" ), content );
    TEMPORARY_MODEL_FILE wrl( wxS( "kictium_968_both.wrl" ), "#VRML V2.0 utf8\n" );
    TEMPORARY_MODEL_FILE wrlAlone( wxS( "kictium_968_alone.wrl" ), "#VRML V2.0 utf8\n" );

    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "WRL" ) );

    FP_3DMODEL model;
    model.m_Filename = wrl.m_path;
    footprint->Add3DModel( &model );

    {
        ALTIUM_PCBLIB_WRITER writer;
        std::vector<uint8_t> bytes = writer.Serialize( { footprint.get() } );
        ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );

        const std::string data = textOf( streamOf( library, { "WRL", "Data" } ) );
        BOOST_CHECK( data.find( "|MODEL.EMBED=TRUE|MODEL.NAME=kictium_968_both.step|" ) != std::string::npos );
        BOOST_CHECK( streamOf( library, { "Library", "Models", "0" } )
                     == ALTIUM_WRITING::zlibCompress( content.data(), content.size() ) );
        BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) ),
                           0u );
    }

    {
        std::unique_ptr<FOOTPRINT> alone = makeFootprint( wxS( "ALONE" ) );
        FP_3DMODEL                 aloneModel;
        aloneModel.m_Filename = wrlAlone.m_path;
        alone->Add3DModel( &aloneModel );

        ALTIUM_PCBLIB_WRITER writer;
        std::vector<uint8_t> bytes = writer.Serialize( { alone.get() } );
        ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );

        const std::string data = textOf( streamOf( library, { "ALONE", "Data" } ) );
        BOOST_CHECK( data.find( "|MODEL.MODELTYPE=0|" ) != std::string::npos );
        BOOST_CHECK( data.find( "kictium_968_alone" ) == std::string::npos );
        BOOST_CHECK_EQUAL( u32At( streamOf( library, { "Library", "Models", "Header" } ), 0 ), 0u );
        BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) ),
                           1u );
    }
}


/// An embedded model keeps its link in a library, listed in Library/Models, and is not reported
BOOST_AUTO_TEST_CASE( EmbeddedModelKeepsItsLinkInTheLibrary )
{
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "EMBEDDED" ) );

    const std::string content = "ISO-10303-21;\nHEADER;\nENDSEC;\nEND-ISO-10303-21;\n";

    auto embedded = std::make_shared<EMBEDDED_FILES::EMBEDDED_FILE>();
    embedded->name = wxS( "body.step" );
    embedded->type = EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::MODEL;
    embedded->decompressedData.assign( content.begin(), content.end() );
    embedded->is_valid = true;
    EMBEDDED_FILES::CompressAndEncode( *embedded );
    footprint->GetEmbeddedFiles()->AddFile( embedded );

    FP_3DMODEL model;
    model.m_Filename = wxS( "kicad-embed://body.step" );
    footprint->Add3DModel( &model );

    ALTIUM_PCBLIB_WRITER writer;
    std::vector<uint8_t> bytes = writer.Serialize( { footprint.get() } );
    ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );

    const std::string data = textOf( streamOf( library, { "EMBEDDED", "Data" } ) );
    BOOST_CHECK( data.find( "|MODEL.EMBED=TRUE|MODEL.NAME=body.step|" ) != std::string::npos );
    BOOST_CHECK( data.find( "|MODEL.MODELTYPE=1|" ) != std::string::npos );
    BOOST_CHECK_EQUAL( u32At( streamOf( library, { "Library", "Models", "Header" } ), 0 ), 1u );
    BOOST_CHECK_EQUAL( writer.GetLosses().count( AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND ) ),
                       0u );
}


/// Altium draws a 3D body's outline hatched on its mechanical layer; the outline is the footprint's courtyard where it
/// has one (#943)
BOOST_AUTO_TEST_CASE( BodyOutlineIsTheCourtyard )
{
    const int mm = 1000000;

    std::unique_ptr<FOOTPRINT> footprint = footprintWithModel( wxS( "BODY_COURTYARD" ) );

    auto courtyard = std::make_unique<PCB_SHAPE>( footprint.get(), SHAPE_T::RECTANGLE );
    courtyard->SetLayer( F_CrtYd );
    courtyard->SetStart( VECTOR2I( -1 * mm, -2 * mm ) );
    courtyard->SetEnd( VECTOR2I( 3 * mm, 1 * mm ) );
    courtyard->SetWidth( 50000 );
    footprint->Add( courtyard.release() );

    std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
    ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );
    auto                 outlines = bodyOutlinesOf( streamOf( library, { "BODY_COURTYARD", "Data" } ) );

    BOOST_REQUIRE_EQUAL( outlines.size(), 1u );
    BOOST_REQUIRE_EQUAL( outlines[0].size(), 4u );

    // Altium's units are 2.54 nm with y up: the corners of the courtyard, anticlockwise
    // BOX2's "top" is its smaller y, which with y up is the lower edge
    const double unit = 1.0 / 2.54;
    BOX2D        box( outlines[0][0], VECTOR2D( 0, 0 ) );
    double       twiceArea = 0;

    for( size_t i = 0; i < 4; i++ )
    {
        const VECTOR2D& a = outlines[0][i];
        const VECTOR2D& b = outlines[0][( i + 1 ) % 4];
        twiceArea += a.x * b.y - b.x * a.y;
        box.Merge( a );
    }

    BOOST_CHECK_GT( twiceArea, 0 );
    BOOST_CHECK_SMALL( box.GetLeft() - ( -1 * mm * unit ), 2.0 );
    BOOST_CHECK_SMALL( box.GetRight() - ( 3 * mm * unit ), 2.0 );
    BOOST_CHECK_SMALL( box.GetTop() - ( -1 * mm * unit ), 2.0 );
    BOOST_CHECK_SMALL( box.GetBottom() - ( 2 * mm * unit ), 2.0 );
}


/// Without a courtyard on its side the outline is the box of the footprint without its texts: here the pad's
BOOST_AUTO_TEST_CASE( BodyOutlineWithoutACourtyardIsTheBoxWithoutTexts )
{
    const int mm = 1000000;

    std::unique_ptr<FOOTPRINT> footprint = footprintWithModel( wxS( "BODY_BOX" ) );
    footprint->Reference().SetVisible( true );

    std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
    ALTIUM_COMPOUND_FILE library( bytes.data(), bytes.size() );
    auto                 outlines = bodyOutlinesOf( streamOf( library, { "BODY_BOX", "Data" } ) );

    BOOST_REQUIRE_EQUAL( outlines.size(), 1u );
    BOOST_REQUIRE_EQUAL( outlines[0].size(), 4u );

    const double unit = 1.0 / 2.54;
    BOX2D        box( outlines[0][0], VECTOR2D( 0, 0 ) );

    for( const VECTOR2D& point : outlines[0] )
        box.Merge( point );

    // the pad is 1 mm square at the origin; the text at (2, -3) mm, 3 mm up in Altium, would reach far beyond it
    const BOX2I expected = footprint->GetBoundingBox( false );
    BOOST_CHECK_SMALL( box.GetLeft() - expected.GetLeft() * unit, 2.0 );
    BOOST_CHECK_SMALL( box.GetRight() - expected.GetRight() * unit, 2.0 );
    BOOST_CHECK_SMALL( box.GetTop() - ( -expected.GetBottom() * unit ), 2.0 );
    BOOST_CHECK_SMALL( box.GetBottom() - ( -expected.GetTop() * unit ), 2.0 );
    BOOST_CHECK_LT( box.GetRight(), 1.5 * mm * unit );
    BOOST_CHECK_LT( box.GetBottom(), 1.5 * mm * unit );
}


// ---- Against the libraries Altium Designer itself wrote (#940) ------------------------------------------------------
//
// qa/data/pcb/plugins/altium/altium-authored/ holds libraries made in Altium Designer 21.7.2 from its defaults. Each
// case here writes the same minimal design with the writer and compares it with Altium's file: only what must be
// the same, and each field left out is named with the reason.

namespace
{

/// The library Altium made of one footprint: PCBComponent_1, with its default through-hole pad at the origin
/// (2 mm round, a 1 mm hole, plated), the pad numbered "6" by the editor's counter
std::unique_ptr<FOOTPRINT> altiumDefaultFootprint()
{
    const int mm = 1000000;

    auto footprint = std::make_unique<FOOTPRINT>( nullptr );
    footprint->SetFPID( LIB_ID( wxEmptyString, wxS( "PCBComponent_1" ) ) );
    footprint->Reference().SetVisible( false );
    footprint->Value().SetVisible( false );

    PAD* pad = addPad( *footprint, wxS( "6" ), PAD_ATTRIB::PTH, VECTOR2I( 0, 0 ), PAD_SHAPE::CIRCLE,
                       VECTOR2I( 2 * mm, 2 * mm ) );
    pad->SetDrillSize( VECTOR2I( 1 * mm, 1 * mm ) );
    return footprint;
}


std::vector<uint8_t> written( const std::vector<const FOOTPRINT*>& aFootprints )
{
    return ALTIUM_PCBLIB_WRITER().Serialize( aFootprints );
}


/// The streams that hold nothing the author chose: counts of what a storage holds, empty lists and Altium's fixed
/// tables. Both files hold the same bytes in them.
const std::vector<std::string> LIBRARY_STREAMS_THE_SAME_IN_EVERY_FILE = {
    "FileVersionInfo/Header",        "Library/ComponentParamsTOC/Header",
    "Library/EmbeddedFonts",         "Library/Header",
    "Library/LayerKindMapping/Data", "Library/LayerKindMapping/Header",
    "Library/Models/Data",           "Library/Models/Header",
    "Library/ModelsNoEmbed/Data",    "Library/ModelsNoEmbed/Header",
    "Library/PadViaLibrary/Header",  "Library/Textures/Data",
    "Library/Textures/Header",
};


/// The compared streams of the footprint's own storage: its name, parameters and wide strings, and the count of its
/// records
const std::vector<std::string> FOOTPRINT_STREAMS_THE_SAME_FOR_THE_SAME_DESIGN = {
    "PCBComponent_1/Header",
    "PCBComponent_1/Parameters",
    "PCBComponent_1/UniqueIDPrimitiveInformation/Header",
    "PCBComponent_1/WideStrings",
};


/// What a library written for the one footprint shares with Altium's own: the storages and streams, every stream that
/// is the same in any such file, the footprint's own storage, and the unique identities but for the identifier
void compareLibraryWithAltiums( const std::vector<uint8_t>& aWritten, const std::string& aAltiumFile )
{
    ALTIUM_AUTHORED::REFERENCE_FILE altium( aAltiumFile );
    ALTIUM_COMPOUND_FILE            ours( aWritten.data(), aWritten.size() );

    const ALTIUM_AUTHORED::LISTING altiumListing = ALTIUM_AUTHORED::ListingOf( altium.m_file );
    const ALTIUM_AUTHORED::LISTING ourListing = ALTIUM_AUTHORED::ListingOf( ours );

    BOOST_CHECK_MESSAGE( ourListing.m_streams == altiumListing.m_streams, "the streams differ from Altium's" );
    BOOST_CHECK_MESSAGE( ourListing.m_storages == altiumListing.m_storages, "the storages differ from Altium's" );

    for( const std::string& path : LIBRARY_STREAMS_THE_SAME_IN_EVERY_FILE )
    {
        BOOST_CHECK_MESSAGE( ALTIUM_AUTHORED::StreamBytes( ours, path )
                                     == ALTIUM_AUTHORED::StreamBytes( altium.m_file, path ),
                             path << " is not what Altium writes" );
    }

    for( const std::string& path : FOOTPRINT_STREAMS_THE_SAME_FOR_THE_SAME_DESIGN )
    {
        BOOST_CHECK_MESSAGE( ALTIUM_AUTHORED::StreamBytes( ours, path )
                                     == ALTIUM_AUTHORED::StreamBytes( altium.m_file, path ),
                             path << " is not what Altium writes" );
    }

    // The footprint's line in the library's table of contents
    BOOST_CHECK( ALTIUM_AUTHORED::StreamBytes( ours, "Library/ComponentParamsTOC/Data" )
                 == ALTIUM_AUTHORED::StreamBytes( altium.m_file, "Library/ComponentParamsTOC/Data" ) );

    // The identity of the pad: its index and kind are fixed, its eight letters are chosen at random in every file
    const std::string identityKey = "|UNIQUEID=";
    const std::string path = "PCBComponent_1/UniqueIDPrimitiveInformation/Data";
    BOOST_CHECK_EQUAL(
            ALTIUM_AUTHORED::WithoutRandomIdentifiers( ALTIUM_AUTHORED::StreamBytes( ours, path ), identityKey ),
            ALTIUM_AUTHORED::WithoutRandomIdentifiers( ALTIUM_AUTHORED::StreamBytes( altium.m_file, path ),
                                                       identityKey ) );

    // FileHeader: the title and the version are fixed; its last eight characters name the library at random
    const std::vector<uint8_t> ourHeader = ALTIUM_AUTHORED::StreamBytes( ours, "FileHeader" );
    const std::vector<uint8_t> altiumHeader = ALTIUM_AUTHORED::StreamBytes( altium.m_file, "FileHeader" );
    BOOST_REQUIRE_EQUAL( ourHeader.size(), altiumHeader.size() );
    BOOST_REQUIRE_GT( ourHeader.size(), 8u );
    BOOST_CHECK( std::equal( ourHeader.begin(), ourHeader.end() - 8, altiumHeader.begin() ) );
}


/// The pad record Altium wrote for its default pad, and the writer's for the same pad: the name block and the
/// three short blocks after it, and the first 97 bytes of the pad's own block (layer, flags, net, component, position,
/// the three sizes, the hole, the three shapes, the direction, plating, the pad mode and the mask expansions). Past
/// byte 97 Altium's block differs from the writer's: see #955.
struct PAD_RECORD
{
    std::vector<uint8_t>              m_nameBlock;
    std::vector<std::vector<uint8_t>> m_blocks;
    size_t                            m_endsAt = 0;
};


PAD_RECORD padRecordOf( const ALTIUM_COMPOUND_FILE& aFile, const std::string& aName )
{
    const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( aFile, aName + "/Data" );
    PAD_RECORD                 record;
    size_t                     at = 0;

    record.m_nameBlock = ALTIUM_AUTHORED::BlocksAt( data, at, 1 )[0];

    BOOST_REQUIRE_LT( at, data.size() );
    BOOST_REQUIRE_EQUAL( data[at], 2 ); // a pad
    at++;

    record.m_blocks = ALTIUM_AUTHORED::BlocksAt( data, at, 6 );
    record.m_endsAt = at;
    BOOST_CHECK_EQUAL( at, data.size() );
    return record;
}


constexpr size_t PAD_BYTES_BEFORE_UNKNOWN_FLAGS = 97;

} // namespace


/// A library of the one footprint, with its one default pad, has the storages and streams of Altium's, every stream
/// Altium writes the same in every file, and the footprint's own parameters
BOOST_AUTO_TEST_CASE( OneFootprintLibraryIsAltiumsOwn )
{
    std::unique_ptr<FOOTPRINT> footprint = altiumDefaultFootprint();
    compareLibraryWithAltiums( written( { footprint.get() } ), "ref-one-footprint.PcbLib" );
}


/// The library's record names, enables and shows its layers as Altium's own library does: Altium's names, and
/// Mechanical 1 enabled in the V9 cache though nothing is on it. Altium reads V9_CACHE_LAYER69_MECHENABLED for the
/// layer tabs; with it FALSE it shows the copper tabs only (#969).
BOOST_AUTO_TEST_CASE( OneFootprintLibraryHasAltiumsLayers )
{
    std::unique_ptr<FOOTPRINT>      footprint = altiumDefaultFootprint();
    const std::vector<uint8_t>      bytes = written( { footprint.get() } );
    ALTIUM_COMPOUND_FILE            ours( bytes.data(), bytes.size() );
    ALTIUM_AUTHORED::REFERENCE_FILE altium( "ref-one-footprint.PcbLib" );

    const auto libraryPropertiesOf = []( const ALTIUM_COMPOUND_FILE& aFile )
    {
        const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( aFile, "Library/Data" );
        size_t                     at = 0;

        return ALTIUM_AUTHORED::PropertiesOf( ALTIUM_AUTHORED::BlocksAt( data, at, 1 ).at( 0 ) );
    };

    const std::map<std::string, std::string> ourProperties = libraryPropertiesOf( ours );
    const std::map<std::string, std::string> altiumProperties = libraryPropertiesOf( altium.m_file );

    // Each layer's name and whether a mechanical layer is enabled, in the layer table, the V9 stack and cache and the
    // V8 stack; the toggles; the layer sets
    const std::regex layerKeys(
            R"(LAYER\d+(NAME|MECHENABLED)|V9_(STACK|CACHE)_LAYER\d+_(NAME|MECHENABLED))"
            R"(|LAYER_V8_\d+(NAME|MECHENABLED)|TOGGLELAYERS|LAYERSET\d+(NAME|LAYERS|ACTIVELAYER\.7))" );
    size_t compared = 0;

    for( const auto& [key, value] : altiumProperties )
    {
        if( !std::regex_match( key, layerKeys ) )
            continue;

        compared++;
        auto found = ourProperties.find( key );
        BOOST_CHECK_MESSAGE( found != ourProperties.end() && found->second == value,
                             key << " is "
                                 << ( found == ourProperties.end() ? std::string( "missing" ) : found->second )
                                 << ", Altium's is " << value );
    }

    BOOST_CHECK_GT( compared, 300u );
    BOOST_CHECK_EQUAL( ourProperties.at( "V9_CACHE_LAYER69_NAME" ), "Mechanical 1" );
    BOOST_CHECK_EQUAL( ourProperties.at( "V9_CACHE_LAYER69_MECHENABLED" ), "TRUE" );
}


/// A library has Top Assembly exactly when something is drawn on the fab layer: a footprint's own text there (here
/// ${REFERENCE}) gives it, as Mechanical 1, shown; the hidden value field on F.Fab that every KiCad footprint has does
/// not, as a library writes no value (#969)
BOOST_AUTO_TEST_CASE( TopAssemblyIsThereExactlyWhenSomethingIsDrawnOnTheFabLayer )
{
    const auto libraryPropertiesOf = []( const std::vector<uint8_t>& aBytes )
    {
        ALTIUM_COMPOUND_FILE       file( aBytes.data(), aBytes.size() );
        const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( file, "Library/Data" );
        size_t                     at = 0;

        return ALTIUM_AUTHORED::PropertiesOf( ALTIUM_AUTHORED::BlocksAt( data, at, 1 ).at( 0 ) );
    };

    const auto isTopAssembly = []( const std::map<std::string, std::string>& aProperties )
    {
        for( int number = 57; number <= 72; number++ )
        {
            auto kind = aProperties.find( "LAYER" + std::to_string( number ) + "MECHKIND" );

            if( kind != aProperties.end() && kind->second == "AssemblyTop" )
                return true;
        }

        return false;
    };

    std::unique_ptr<FOOTPRINT> plain = altiumDefaultFootprint();
    BOOST_REQUIRE_EQUAL( plain->Value().GetLayer(), F_Fab );

    const std::map<std::string, std::string> plainProperties = libraryPropertiesOf( written( { plain.get() } ) );

    BOOST_CHECK( !isTopAssembly( plainProperties ) );
    BOOST_CHECK_EQUAL( plainProperties.at( "LAYER57NAME" ), "Mechanical 1" );

    std::unique_ptr<FOOTPRINT> drawn = altiumDefaultFootprint();
    addText( *drawn, wxS( "${REFERENCE}" ), F_Fab, VECTOR2I( 0, 0 ), 1000000, 0.0 );

    const std::map<std::string, std::string> drawnProperties = libraryPropertiesOf( written( { drawn.get() } ) );

    BOOST_CHECK( isTopAssembly( drawnProperties ) );
    BOOST_CHECK_EQUAL( drawnProperties.at( "LAYER57NAME" ), "Top Assembly" );
    BOOST_CHECK_EQUAL( drawnProperties.at( "LAYER57MECHKIND" ), "AssemblyTop" );
    BOOST_CHECK_EQUAL( drawnProperties.at( "LAYER57MECHENABLED" ), "TRUE" );
    BOOST_CHECK_EQUAL( drawnProperties.at( "TOGGLELAYERS" ).at( 56 ), '1' );

    // Its other side is there and paired with it, so that Altium moves the text of a component it flips (#989); a
    // library with nothing on either side has no pair
    BOOST_CHECK_EQUAL( drawnProperties.at( "LAYER58MECHKIND" ), "AssemblyBottom" );
    BOOST_CHECK_EQUAL( drawnProperties.at( "MECHPAIR0L1" ), "MECHANICAL1" );
    BOOST_CHECK_EQUAL( drawnProperties.at( "MECHPAIR0L2" ), "MECHANICAL2" );
    BOOST_CHECK( !drawnProperties.count( "MECHPAIR1L1" ) );
    BOOST_CHECK( !plainProperties.count( "MECHPAIR0L1" ) );
}


/// Altium keeps a library's mechanical pairs after its layer sets, where a board has them after the copper pairs (#989)
BOOST_AUTO_TEST_CASE( ALibrarysPairsFollowItsLayerSets )
{
    std::unique_ptr<FOOTPRINT> drawn = altiumDefaultFootprint();
    addText( *drawn, wxS( "${REFERENCE}" ), F_Fab, VECTOR2I( 0, 0 ), 1000000, 0.0 );

    const std::vector<uint8_t> bytes = written( { drawn.get() } );
    ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );
    const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( file, "Library/Data" );
    const std::string          text( data.begin(), data.end() );

    BOOST_CHECK( text.find( "|LAYERSET5FLIPBOARD=FALSE|MECHPAIR0L1=MECHANICAL1|MECHPAIR0L2=MECHANICAL2|RECORD=Board" )
                 != std::string::npos );
}


/// The pad's record: its blocks, in number and their lengths (but the pad's own and the last), and the bytes of the
/// name, the flags blocks and the front of the pad's own
BOOST_AUTO_TEST_CASE( PadRecordHasTheBlocksOfAltiumsOwn )
{
    std::unique_ptr<FOOTPRINT>      footprint = altiumDefaultFootprint();
    const std::vector<uint8_t>      bytes = written( { footprint.get() } );
    ALTIUM_COMPOUND_FILE            ours( bytes.data(), bytes.size() );
    ALTIUM_AUTHORED::REFERENCE_FILE altium( "ref-one-footprint.PcbLib" );

    const PAD_RECORD ourPad = padRecordOf( ours, "PCBComponent_1" );
    const PAD_RECORD altiumPad = padRecordOf( altium.m_file, "PCBComponent_1" );

    // The library's own name block: its length and the name
    BOOST_CHECK( ourPad.m_nameBlock == altiumPad.m_nameBlock );

    BOOST_REQUIRE_EQUAL( ourPad.m_blocks.size(), altiumPad.m_blocks.size() );

    // Blocks 1 to 4: the pad's number (the editor's counter gave Altium's 6, the case gives the same), the layer
    // block, the short text block (|&|0) and the empty block after it
    for( size_t block = 0; block < 4; block++ )
        BOOST_CHECK_MESSAGE( ourPad.m_blocks[block] == altiumPad.m_blocks[block], "pad block " << block + 1 );

    // The block of the geometry, to the bytes whose meaning the importer does not read
    BOOST_REQUIRE_GE( ourPad.m_blocks[4].size(), PAD_BYTES_BEFORE_UNKNOWN_FLAGS );
    BOOST_REQUIRE_GE( altiumPad.m_blocks[4].size(), PAD_BYTES_BEFORE_UNKNOWN_FLAGS );
    BOOST_CHECK( std::equal( ourPad.m_blocks[4].begin(), ourPad.m_blocks[4].begin() + PAD_BYTES_BEFORE_UNKNOWN_FLAGS,
                             altiumPad.m_blocks[4].begin() ) );
}


namespace
{

/// A record of a footprint's Data stream: its type and its blocks (a pad has six, a text two, any other one)
struct RECORD
{
    int                               m_type = 0;
    std::vector<std::vector<uint8_t>> m_blocks;
};


/// The records of a footprint's Data stream after its name block
std::vector<RECORD> recordsOf( const ALTIUM_COMPOUND_FILE& aFile, const std::string& aName )
{
    const std::vector<uint8_t> data = ALTIUM_AUTHORED::StreamBytes( aFile, aName + "/Data" );
    std::vector<RECORD>        records;
    size_t                     at = 0;

    ALTIUM_AUTHORED::BlocksAt( data, at, 1 ); // the name

    while( at < data.size() )
    {
        RECORD record;
        record.m_type = data[at++];
        record.m_blocks = ALTIUM_AUTHORED::BlocksAt( data, at, record.m_type == 2 ? 6 : record.m_type == 5 ? 2 : 1 );
        records.push_back( record );
    }

    return records;
}


/// What Altium's library of "turned text and body" holds: the default pad, the string "String" on the top overlay
/// turned a half turn and not mirrored, and a 3D body (Altium's is an extruded outline of three points on Mechanical
/// 1, which a footprint cannot say; the footprint here has a 3D model, which is written as a body of its own kind)
std::unique_ptr<FOOTPRINT> altiumTurnedTextAndBodyFootprint()
{
    const int mm = 1000000;

    std::unique_ptr<FOOTPRINT> footprint = altiumDefaultFootprint();

    auto text = std::make_unique<PCB_TEXT>( footprint.get() );
    text->SetText( wxS( "String" ) );
    text->SetLayer( F_SilkS );
    text->SetTextSize( VECTOR2I( mm, mm ) );
    text->SetTextPos( VECTOR2I( 0, 3 * mm ) );
    text->SetTextAngleDegrees( 180 );
    text->SetKeepUpright( false );
    footprint->Add( text.release() );

    FP_3DMODEL model;
    model.m_Filename = wxS( "${KICAD9_3DMODEL_DIR}/Package/Body.step" );
    footprint->Add3DModel( &model );
    return footprint;
}

} // namespace


/// The library with a turned string and a body: Altium's streams, and in the footprint the kinds of record Altium's
/// has, in its order, with the string's record the same length
BOOST_AUTO_TEST_CASE( TurnedTextAndBodyLibraryIsAltiumsOwn )
{
    std::unique_ptr<FOOTPRINT>      footprint = altiumTurnedTextAndBodyFootprint();
    const std::vector<uint8_t>      bytes = written( { footprint.get() } );
    ALTIUM_COMPOUND_FILE            ours( bytes.data(), bytes.size() );
    ALTIUM_AUTHORED::REFERENCE_FILE altium( "ref-turned-text-and-body.PcbLib" );

    const ALTIUM_AUTHORED::LISTING ourListing = ALTIUM_AUTHORED::ListingOf( ours );
    const ALTIUM_AUTHORED::LISTING altiumListing = ALTIUM_AUTHORED::ListingOf( altium.m_file );
    BOOST_CHECK( ourListing.m_streams == altiumListing.m_streams );
    BOOST_CHECK( ourListing.m_storages == altiumListing.m_storages );

    for( const std::string& path : FOOTPRINT_STREAMS_THE_SAME_FOR_THE_SAME_DESIGN )
        BOOST_CHECK_MESSAGE( ALTIUM_AUTHORED::StreamBytes( ours, path )
                                     == ALTIUM_AUTHORED::StreamBytes( altium.m_file, path ),
                             path << " is not what Altium writes" );

    const std::vector<RECORD> ourRecords = recordsOf( ours, "PCBComponent_1" );
    const std::vector<RECORD> altiumRecords = recordsOf( altium.m_file, "PCBComponent_1" );

    BOOST_REQUIRE_EQUAL( ourRecords.size(), altiumRecords.size() );

    for( size_t i = 0; i < ourRecords.size(); i++ )
        BOOST_CHECK_EQUAL( ourRecords[i].m_type, altiumRecords[i].m_type );

    // The string: the record is the same length in both blocks, and the layer, flags and ownership (the first 13
    // bytes), the mirror flag and the half turn (9 bytes from byte 26) are the same. The position, height and the font
    // are the author's.
    BOOST_REQUIRE_EQUAL( ourRecords[1].m_type, 5 );
    BOOST_REQUIRE_EQUAL( ourRecords[1].m_blocks.size(), 2u );
    BOOST_CHECK_EQUAL( ourRecords[1].m_blocks[0].size(), altiumRecords[1].m_blocks[0].size() );
    BOOST_CHECK( ourRecords[1].m_blocks[1] == altiumRecords[1].m_blocks[1] );

    const std::vector<uint8_t>& ourText = ourRecords[1].m_blocks[0];
    const std::vector<uint8_t>& altiumText = altiumRecords[1].m_blocks[0];
    BOOST_REQUIRE_GE( ourText.size(), 35u );
    BOOST_CHECK( std::equal( ourText.begin(), ourText.begin() + 13, altiumText.begin() ) );
    BOOST_CHECK( std::equal( ourText.begin() + 26, ourText.begin() + 35, altiumText.begin() + 26 ) );

    // The body's record is not compared further: Altium's is an extruded outline (MODELTYPE=0) and the writer's is
    // the footprint's linked model (MODELTYPE=1), so their properties and lengths are of two kinds of body.
    BOOST_CHECK_EQUAL( ourRecords[2].m_type, 12 );
}


/// Byte 240 of a text record says whether Altium places the text from its location (bytes 244 to 251) and its
/// justification. Altium Designer 21.7.2 moved a string whose location was patched, and one whose justification was,
/// when the flag was set; with it clear it kept the position (bytes 13 to 20) and wrote the location as a copy of it.
/// A string of one line is written with the flag clear, so it stays where the writer put it, and its location is the
/// copy of its position Altium would write, not the template's point, which would move the text there if the flag
/// were set (#970)
BOOST_AUTO_TEST_CASE( StringOfOneLineHasItsPositionForItsLocation )
{
    for( double degrees : { 0.0, 90.0, 180.0, 270.0 } )
    {
        std::unique_ptr<FOOTPRINT> footprint = footprintWithText( wxS( "LOCATED" ), degrees, false );
        const std::vector<uint8_t> bytes = written( { footprint.get() } );
        ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );
        const std::vector<RECORD>  records = recordsOf( file, "LOCATED" );

        int strings = 0;

        for( const RECORD& record : records )
        {
            if( record.m_type != 5 )
                continue;

            const std::vector<uint8_t>& text = record.m_blocks[0];
            BOOST_REQUIRE_EQUAL( text.size(), 252u );
            BOOST_CHECK_EQUAL( text[240], 0 );
            BOOST_CHECK_MESSAGE( std::equal( text.begin() + 13, text.begin() + 21, text.begin() + 244 ),
                                 "the location is not the position at " << degrees << " degrees" );
            strings++;
        }

        BOOST_CHECK_EQUAL( strings, 1 );
    }
}


/// A footprint named LINES whose one text reads \a aText, justified as given, at \a aDegrees
static std::unique_ptr<FOOTPRINT> footprintWithLines( GR_TEXT_H_ALIGN_T aHorizontal, GR_TEXT_V_ALIGN_T aVertical,
                                                      double aDegrees, const wxString& aText = wxS( "TWO\nLINES" ) )
{
    std::unique_ptr<FOOTPRINT> footprint = footprintWithText( wxS( "LINES" ), aDegrees, false );

    for( BOARD_ITEM* item : footprint->GraphicalItems() )
    {
        if( item->Type() != PCB_TEXT_T )
            continue;

        PCB_TEXT* text = static_cast<PCB_TEXT*>( item );
        text->SetText( aText );
        text->SetHorizJustify( aHorizontal );
        text->SetVertJustify( aVertical );
        text->SetTextThickness( 125000 );
    }

    return footprint;
}


/// The library \a aLibrary with the first block of each text record of footprint \a aFootprint passed through
/// \a aPatch, written as a new compound file
static std::vector<uint8_t> withTextRecords( const std::vector<uint8_t>& aLibrary, const std::string& aFootprint,
                                             const std::function<void( std::vector<uint8_t>& )>& aPatch )
{
    ALTIUM_COMPOUND_FILE           file( aLibrary.data(), aLibrary.size() );
    const ALTIUM_AUTHORED::LISTING listing = ALTIUM_AUTHORED::ListingOf( file );
    COMPOUND_FILE_WRITER           out;

    for( const std::string& storage : listing.m_storages )
        out.AddStorage( storage );

    for( const std::string& stream : listing.m_streams )
    {
        std::vector<uint8_t> bytes = ALTIUM_AUTHORED::StreamBytes( file, stream );

        if( stream == aFootprint + "/Data" )
        {
            std::vector<uint8_t> patched;
            size_t               at = 0;
            auto                 copyBlocks = [&]( int aCount, bool aIsText )
            {
                for( int i = 0; i < aCount; i++ )
                {
                    uint32_t             size = ALTIUM_AUTHORED::U32At( bytes, at );
                    std::vector<uint8_t> block( bytes.begin() + at + 4, bytes.begin() + at + 4 + size );
                    at += 4 + size;

                    if( aIsText && i == 0 )
                        aPatch( block );

                    for( int shift = 0; shift < 32; shift += 8 )
                        patched.push_back( static_cast<uint8_t>( block.size() >> shift ) );

                    patched.insert( patched.end(), block.begin(), block.end() );
                }
            };

            copyBlocks( 1, false ); // the name

            while( at < bytes.size() )
            {
                const int type = bytes[at++];
                patched.push_back( static_cast<uint8_t>( type ) );
                copyBlocks( type == 2 ? 6 : type == 5 ? 2 : 1, type == 5 );
            }

            bytes = patched;
        }

        out.AddStream( stream, bytes );
    }

    return out.ToBuffer();
}


/// The footprints of the library \a aBytes, read by the reader from a file
static std::vector<std::unique_ptr<FOOTPRINT>> readLibrary( const std::vector<uint8_t>& aBytes, const wxString& aStem )
{
    wxFileName output = tempLibrary( aStem );

    {
        std::ofstream stream( output.GetFullPath().ToStdString(), std::ios::binary );
        stream.write( reinterpret_cast<const char*>( aBytes.data() ), static_cast<std::streamsize>( aBytes.size() ) );
    }

    std::vector<std::unique_ptr<FOOTPRINT>> result = loadAll( output.GetFullPath() );
    removeTemp( output );
    return result;
}


/// The kinds of the texts of the one footprint of \a aFootprints that hold \a aPart, and the first of them
static std::pair<std::vector<KICAD_T>, const BOARD_ITEM*>
linesOf( const std::vector<std::unique_ptr<FOOTPRINT>>& aFootprints, const wxString& aPart = wxS( "LINES" ) )
{
    std::vector<KICAD_T> kinds;
    const BOARD_ITEM*    first = nullptr;

    BOOST_REQUIRE_EQUAL( aFootprints.size(), 1u );

    for( BOARD_ITEM* item : aFootprints[0]->GraphicalItems() )
    {
        const EDA_TEXT* text = dynamic_cast<const EDA_TEXT*>( item );

        if( text && text->GetText().Contains( aPart ) )
        {
            kinds.push_back( item->Type() );

            if( !first )
                first = item;
        }
    }

    return { kinds, first };
}


/// Altium draws a string's line break as nothing, so a text of several lines came out on one row. Altium holds such a
/// text as a text frame, which it makes of any string with a line break: byte 230 set, its lines broken by a carriage
/// return and a line feed, its width and height those of its lines, its justification at 132 with byte 240 set, and
/// its location the point of the frame the justification names (Altium Designer 21.7.2, #1022). The text is written
/// so, and the reader makes a text of it again: its kind, lines, alignment, anchor and angle come back.
BOOST_AUTO_TEST_CASE( TextOfSeveralLinesIsAFrameAndComesBackAsItWas )
{
    for( double degrees : { 0.0, 90.0 } )
    {
        for( GR_TEXT_H_ALIGN_T horizontal : { GR_TEXT_H_ALIGN_LEFT, GR_TEXT_H_ALIGN_CENTER, GR_TEXT_H_ALIGN_RIGHT } )
        {
            for( GR_TEXT_V_ALIGN_T vertical : { GR_TEXT_V_ALIGN_TOP, GR_TEXT_V_ALIGN_CENTER, GR_TEXT_V_ALIGN_BOTTOM } )
            {
                BOOST_TEST_CONTEXT( "horizontal " << static_cast<int>( horizontal ) << ", vertical "
                                                  << static_cast<int>( vertical ) << ", " << degrees << " degrees" )
                {
                    std::unique_ptr<FOOTPRINT> footprint = footprintWithLines( horizontal, vertical, degrees );
                    const PCB_TEXT*            text = nullptr;

                    for( BOARD_ITEM* item : footprint->GraphicalItems() )
                    {
                        if( item->Type() == PCB_TEXT_T )
                            text = static_cast<const PCB_TEXT*>( item );
                    }

                    BOOST_REQUIRE( text );

                    // ALTIUM_TEXT_POSITION: left top 1 to right bottom 9, by column then row
                    const int column = horizontal == GR_TEXT_H_ALIGN_LEFT     ? 0
                                       : horizontal == GR_TEXT_H_ALIGN_CENTER ? 1
                                                                              : 2;
                    const int row = vertical == GR_TEXT_V_ALIGN_TOP ? 0 : vertical == GR_TEXT_V_ALIGN_CENTER ? 1 : 2;

                    ALTIUM_PCBLIB_WRITER       writer;
                    const std::vector<uint8_t> bytes = writer.Serialize( { footprint.get() } );
                    ALTIUM_COMPOUND_FILE       file( bytes.data(), bytes.size() );
                    int                        frames = 0;

                    for( const RECORD& record : recordsOf( file, "LINES" ) )
                    {
                        if( record.m_type != 5 )
                            continue;

                        const std::vector<uint8_t>& frame = record.m_blocks[0];
                        BOOST_REQUIRE_EQUAL( frame.size(), 252u );
                        BOOST_CHECK_EQUAL( frame[230], 1 );
                        BOOST_CHECK_EQUAL( frame[240], 1 );
                        BOOST_CHECK_EQUAL( frame[132], 1 + 3 * column + row );
                        BOOST_CHECK( textOf( record.m_blocks[1] ).find( "TWO\r\nLINES" ) != std::string::npos );
                        frames++;
                    }

                    BOOST_CHECK_EQUAL( frames, 1 );
                    BOOST_CHECK( textOf( ALTIUM_AUTHORED::StreamBytes( file, "LINES/WideStrings" ) )
                                         .find( "=84,87,79,13,10,76" )
                                 != std::string::npos );

                    // The footprint's hidden reference and value are its only losses
                    for( const auto& [reason, count] : writer.GetLosses() )
                        BOOST_CHECK_EQUAL( reason, wxS( "hidden reference or value" ) );

                    std::vector<std::unique_ptr<FOOTPRINT>> footprints;
                    footprints.push_back( std::move( footprint ) );
                    const std::vector<std::unique_ptr<FOOTPRINT>> reread = throughTheReader( footprints );
                    auto [kinds, item] = linesOf( reread );
                    const EDA_TEXT* back = dynamic_cast<const EDA_TEXT*>( item );

                    BOOST_REQUIRE_EQUAL( kinds.size(), 1u );
                    BOOST_CHECK_EQUAL( kinds[0], PCB_TEXT_T );
                    BOOST_REQUIRE( back );
                    BOOST_CHECK( back->GetText() == wxS( "TWO\nLINES" ) );
                    BOOST_CHECK_EQUAL( back->GetHorizJustify(), horizontal );
                    BOOST_CHECK_EQUAL( back->GetVertJustify(), vertical );
                    BOOST_CHECK_EQUAL( back->GetTextAngle().AsDegrees(), degrees );

                    BOOST_CHECK_MESSAGE( ( back->GetTextPos() - text->GetTextPos() ).EuclideanNorm() <= TEXT_TOLERANCE,
                                         "anchor " << back->GetTextPos() << ", was " << text->GetTextPos() );
                }
            }
        }
    }
}


/// A frame is read as a text only when it is what Altium makes of a string with a line break: lines, no border, not
/// inverted, and sized to its lines. Altium's own frame of "ALPHA\r\nBETA" at 62.992 mil (stroke 7.874 mil, serif) is
/// 312.65 by 173.20 mil (21.7.2, #1022); one written with those numbers is read as a text. A frame twice the size of
/// its lines, one with a margin, and a frame of one line were drawn by their author and stay text boxes. An inverted
/// frame was never a text box (a text box cannot be knocked out) and is still read as a knocked-out text.
BOOST_AUTO_TEST_CASE( OnlyAFrameOfTextLinesIsReadAsText )
{
    std::unique_ptr<FOOTPRINT> footprint = footprintWithLines( GR_TEXT_H_ALIGN_LEFT, GR_TEXT_V_ALIGN_CENTER, 0.0 );
    const std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );

    auto putI32 = []( std::vector<uint8_t>& aBlock, size_t aAt, int32_t aValue )
    {
        for( int i = 0; i < 4; i++ )
            aBlock[aAt + i] = static_cast<uint8_t>( static_cast<uint32_t>( aValue ) >> ( 8 * i ) );
    };

    auto i32At = []( const std::vector<uint8_t>& aBlock, size_t aAt )
    {
        return static_cast<int32_t>( ALTIUM_AUTHORED::U32At( aBlock, aAt ) );
    };

    struct VARIANT
    {
        const char*                                  m_name;
        std::function<void( std::vector<uint8_t>& )> m_patch;
        KICAD_T                                      m_kind;
    };

    // Altium's own frame of the same lines, in its units of 0.0001 mil
    {
        std::unique_ptr<FOOTPRINT> altiums =
                footprintWithLines( GR_TEXT_H_ALIGN_LEFT, GR_TEXT_V_ALIGN_CENTER, 0.0, wxS( "ALPHA\nBETA" ) );
        const std::vector<uint8_t> altiumBytes = ALTIUM_PCBLIB_WRITER().Serialize( { altiums.get() } );

        const std::vector<std::unique_ptr<FOOTPRINT>> read =
                readLibrary( withTextRecords( altiumBytes, "LINES",
                                              [&]( std::vector<uint8_t>& aBlock )
                                              {
                                                  putI32( aBlock, 21, 629921 ); // height
                                                  aBlock[25] = 3;               // serif
                                                  putI32( aBlock, 36, 78740 );  // stroke
                                                  putI32( aBlock, 124, 3126472 );
                                                  putI32( aBlock, 128, 1731985 );
                                              } ),
                             wxS( "kictium_pcblib_frames" ) );
        auto [kinds, item] = linesOf( read, wxS( "BETA" ) );

        BOOST_REQUIRE_EQUAL( kinds.size(), 1u );
        BOOST_CHECK_EQUAL( kinds[0], PCB_TEXT_T );
    }

    const VARIANT variants[] = { { "twice its lines",
                                   [&]( std::vector<uint8_t>& aBlock )
                                   {
                                       putI32( aBlock, 124, 2 * i32At( aBlock, 124 ) );
                                       putI32( aBlock, 128, 2 * i32At( aBlock, 128 ) );
                                   },
                                   PCB_TEXTBOX_T },
                                 { "a margin",
                                   [&]( std::vector<uint8_t>& aBlock )
                                   {
                                       putI32( aBlock, 111, 100000 ); // 10 mil
                                   },
                                   PCB_TEXTBOX_T },
                                 { "inverted",
                                   [&]( std::vector<uint8_t>& aBlock )
                                   {
                                       aBlock[43] = 1;  // TrueType, at both places the reader reads it: it
                                       aBlock[160] = 1; // drops a stroke text's inversion, as Altium does
                                       aBlock[110] = 1; // inverted
                                   },
                                   PCB_TEXT_T } };

    for( const VARIANT& variant : variants )
    {
        BOOST_TEST_CONTEXT( variant.m_name )
        {
            const std::vector<std::unique_ptr<FOOTPRINT>> read =
                    readLibrary( withTextRecords( bytes, "LINES", variant.m_patch ), wxS( "kictium_pcblib_frames" ) );
            auto [kinds, item] = linesOf( read );

            BOOST_REQUIRE_EQUAL( kinds.size(), 1u );
            BOOST_CHECK_EQUAL( kinds[0], variant.m_kind );

            if( std::string( variant.m_name ) == "inverted" )
                BOOST_CHECK( item->IsKnockout() );
        }
    }

    // A frame of one line
    std::unique_ptr<FOOTPRINT> single = footprintWithText( wxS( "LINES" ), 0.0, false );

    for( BOARD_ITEM* item : single->GraphicalItems() )
    {
        if( item->Type() == PCB_TEXT_T )
            static_cast<PCB_TEXT*>( item )->SetText( wxS( "ONE LINES" ) );
    }

    const std::vector<uint8_t>                    singleBytes = ALTIUM_PCBLIB_WRITER().Serialize( { single.get() } );
    const std::vector<std::unique_ptr<FOOTPRINT>> read =
            readLibrary( withTextRecords( singleBytes, "LINES",
                                          []( std::vector<uint8_t>& aBlock )
                                          {
                                              aBlock[230] = 1;
                                          } ),
                         wxS( "kictium_pcblib_frames" ) );
    auto [kinds, item] = linesOf( read );

    BOOST_REQUIRE_EQUAL( kinds.size(), 1u );
    BOOST_CHECK_EQUAL( kinds[0], PCB_TEXTBOX_T );
}


/// A footprint with one embedded STEP model holding the text given
static std::unique_ptr<FOOTPRINT> footprintWithEmbeddedModel( const wxString& aName, const std::string& aContent )
{
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( aName );

    auto embedded = std::make_shared<EMBEDDED_FILES::EMBEDDED_FILE>();
    embedded->name = wxS( "body.step" );
    embedded->type = EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::MODEL;
    embedded->decompressedData.assign( aContent.begin(), aContent.end() );
    embedded->is_valid = true;
    EMBEDDED_FILES::CompressAndEncode( *embedded );
    footprint->GetEmbeddedFiles()->AddFile( embedded );

    FP_3DMODEL model;
    model.m_Filename = wxS( "kicad-embed://body.step" );
    footprint->Add3DModel( &model );
    return footprint;
}


/// Two libraries whose footprints are the same and whose embedded models differ are two libraries, so the models
/// seed the identifier too: with the footprints alone, Altium would open the second beside the first modified (#983)
BOOST_AUTO_TEST_CASE( ModelsSeedTheLibraryIdentifier )
{
    const std::string cube = "ISO-10303-21;\nHEADER;\n/* cube */\nENDSEC;\nEND-ISO-10303-21;\n";
    const std::string block = "ISO-10303-21;\nHEADER;\n/* block */\nENDSEC;\nEND-ISO-10303-21;\n";

    std::unique_ptr<FOOTPRINT> withCube = footprintWithEmbeddedModel( wxS( "BODY" ), cube );
    std::unique_ptr<FOOTPRINT> withBlock = footprintWithEmbeddedModel( wxS( "BODY" ), block );
    std::unique_ptr<FOOTPRINT> withCubeAgain = footprintWithEmbeddedModel( wxS( "BODY" ), cube );

    // The footprints' own records are the same: only the model differs
    {
        std::vector<uint8_t> cubeBytes = ALTIUM_PCBLIB_WRITER().Serialize( { withCube.get() } );
        std::vector<uint8_t> blockBytes = ALTIUM_PCBLIB_WRITER().Serialize( { withBlock.get() } );
        ALTIUM_COMPOUND_FILE cubeFile( cubeBytes.data(), cubeBytes.size() );
        ALTIUM_COMPOUND_FILE blockFile( blockBytes.data(), blockBytes.size() );

        BOOST_CHECK( streamOf( cubeFile, { "BODY", "Data" } ) == streamOf( blockFile, { "BODY", "Data" } ) );
    }

    BOOST_CHECK_NE( libraryIdentifierOf( { withCube.get() } ), libraryIdentifierOf( { withBlock.get() } ) );
    BOOST_CHECK_EQUAL( libraryIdentifierOf( { withCube.get() } ), libraryIdentifierOf( { withCubeAgain.get() } ) );
}


/// Altium names the pad and via library of every library it writes <Local> and gives it a GUID of its own. The
/// writer wrote a zero GUID and no name, which Altium keeps on a save (#970). Its GUID comes from the same seed as the
/// library's identifier.
BOOST_AUTO_TEST_CASE( PadViaLibraryIsLocalWithAGuidOfItsOwn )
{
    auto padViaLibraryOf = []( const std::vector<const FOOTPRINT*>& aFootprints )
    {
        std::vector<uint8_t> buffer = ALTIUM_PCBLIB_WRITER().Serialize( aFootprints );
        ALTIUM_COMPOUND_FILE file( buffer.data(), buffer.size() );
        return textOf( streamOf( file, { "Library", "PadViaLibrary", "Data" } ) );
    };

    auto guidIn = []( const std::string& aRecord )
    {
        const std::string key = "|PADVIALIBRARY.LIBRARYID=";
        const size_t      at = aRecord.find( key );

        BOOST_REQUIRE( at != std::string::npos );
        return aRecord.substr( at + key.size(), 38 );
    };

    std::unique_ptr<FOOTPRINT> first = makeFootprint( wxS( "FIRST" ) );
    std::unique_ptr<FOOTPRINT> second = makeFootprint( wxS( "SECOND" ) );

    const std::string ofFirst = padViaLibraryOf( { first.get() } );
    const std::string guid = guidIn( ofFirst );

    BOOST_CHECK( ofFirst.find( "|PADVIALIBRARY.LIBRARYNAME=<Local>|" ) != std::string::npos );
    BOOST_CHECK( ofFirst.find( "|PADVIALIBRARY.DISPLAYUNITS=1" ) != std::string::npos );
    BOOST_CHECK_EQUAL( guid.front(), '{' );
    BOOST_CHECK_EQUAL( guid.back(), '}' );
    BOOST_CHECK_NE( guid, "{00000000-0000-0000-0000-000000000000}" );

    BOOST_CHECK_EQUAL( guidIn( padViaLibraryOf( { first.get() } ) ), guid );
    BOOST_CHECK_NE( guidIn( padViaLibraryOf( { second.get() } ) ), guid );
}


/// A footprint's text box keeps negative margins in a library too (#1379)
BOOST_AUTO_TEST_CASE( TextBoxNegativeMarginsAreKeptInALibrary )
{
    FOOTPRINT footprint( nullptr );
    footprint.SetFPID( LIB_ID( wxEmptyString, wxS( "MARGINS" ) ) );

    PCB_TEXTBOX* box = new PCB_TEXTBOX( &footprint );
    box->SetLayer( F_SilkS );
    box->SetText( wxS( "BOX" ) );
    box->SetTextSize( VECTOR2I( 1000000, 1000000 ) );
    box->SetStart( VECTOR2I( 0, 0 ) );
    box->SetEnd( VECTOR2I( 10000000, 3000000 ) );
    box->SetBorderEnabled( false );
    box->SetMarginLeft( -200000 );
    box->SetMarginTop( -200000 );
    box->SetMarginRight( -200000 );
    box->SetMarginBottom( -200000 );
    footprint.Add( box );

    const wxFileName     output = tempLibrary( wxS( "kictium_pcblib_negative_margins" ) );
    ALTIUM_PCBLIB_WRITER writer;

    writer.Write( output.GetFullPath(), { &footprint } );

    for( const auto& [reason, number] : writer.GetLosses() )
        BOOST_CHECK_MESSAGE( !reason.Contains( wxS( "text" ) ), reason << ": " << number );

    std::vector<std::unique_ptr<FOOTPRINT>> reread = loadAll( output.GetFullPath() );
    removeTemp( output );
    BOOST_REQUIRE_EQUAL( reread.size(), 1 );

    const PCB_TEXTBOX* read = nullptr;

    for( const BOARD_ITEM* item : reread.front()->GraphicalItems() )
    {
        if( item->Type() == PCB_TEXTBOX_T )
            read = static_cast<const PCB_TEXTBOX*>( item );
    }

    BOOST_REQUIRE( read );

    for( int margin : { read->GetMarginLeft(), read->GetMarginTop(), read->GetMarginRight(), read->GetMarginBottom() } )
        BOOST_CHECK_LE( std::abs( margin + 200000 ), 3 );
}


// "|" ends a property: a footprint's name and description must not put one into the library's records
BOOST_AUTO_TEST_CASE( SeparatorInANameOrDescriptionDoesNotEndItsProperty )
{
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( wxS( "R|1" ) );
    footprint->SetLibDescription( wxS( "one|two" ) );

    const std::vector<uint8_t> buffer = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
    ALTIUM_COMPOUND_FILE       file( buffer.data(), buffer.size() );

    const std::vector<uint8_t> toc = streamOf( file, { "Library", "ComponentParamsTOC", "Data" } );
    BOOST_CHECK( std::string( toc.begin(), toc.end() ).find( "Name=R_1|Pad Count=" ) != std::string::npos );
    BOOST_CHECK( std::string( toc.begin(), toc.end() ).find( "Description=one_two\r\n" ) != std::string::npos );

    const std::vector<uint8_t> parameters = streamOf( file, { "R|1", "Parameters" } );
    const std::string          text( parameters.begin(), parameters.end() );

    BOOST_CHECK( text.find( "|PATTERN=R_1|UNICODE__PATTERN=82,124,49|" ) != std::string::npos );
    BOOST_CHECK( text.find( "|DESCRIPTION=one_two|" ) != std::string::npos );
}


BOOST_AUTO_TEST_SUITE_END()
