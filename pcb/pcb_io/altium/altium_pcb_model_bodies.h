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

#ifndef ALTIUM_PCB_MODEL_BODIES_H
#define ALTIUM_PCB_MODEL_BODIES_H

#include "altium_pcb_losses.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <3d_rendering/3d_placeholder_utils.h>
#include <convert_shape_list_to_polygon.h>
#include <filename_resolver.h>
#include <footprint.h>
#include <geometry/eda_angle.h>
#include <geometry/shape_poly_set.h>
#include <pcb_3d_body.h>
#include <pcb_shape.h>
#include <math/vector2d.h>
#include <pgm_base.h>
#include <fmt/format.h>

#include <wx/filename.h>
#include <wx/string.h>

/// The parts of the Altium PCB writers (altium_pcblib_writer.cpp, altium_pcbdoc_writer.cpp) that more
/// than one of their files uses (#867); internal to them.
namespace ALTIUM_PCB_WRITING
{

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
    /// The bodies of a board or a library, whose linked models are looked for as those of \a aProject are
    explicit MODEL_BODIES( const PROJECT* aProject )
    {
        m_resolver.Set3DConfigDir( wxT( "" ) );
        m_resolver.SetProgramBase( &Pgm() );

        if( aProject )
            m_resolver.SetProject( aProject );
    }

    /**
     * The bodies of \a aFootprint's models, placed from the footprint where it stands: on a board, with the component
     * \a index it is, and in a library with 0xFFFF and the footprint at the origin, turned to none and not flipped.
     *
     * Altium Designer does not load a model that a board or a library only links: the body opens as an outline, and
     * the first save removes every MODEL key (#968, #1184). So a linked model's STEP file is looked for and embedded,
     * once for each file however many footprints use it. A model with no STEP file is written as an extruded outline
     * of the footprint, in the form of the extruded bodies of Altium's own libraries, and counted as a loss once for
     * each model.
     */
    void Add( const FOOTPRINT* footprint, uint16_t index, std::map<wxString, int>& aLosses )
    {
        const bool     isFlipped = footprint->IsFlipped();
        EDA_ANGLE      orientation = footprint->GetOrientation();
        const VECTOR2I footprintPosition = footprint->GetPosition();

        if( isFlipped )
            orientation = -orientation;

        for( const PCB_3D_BODY* body : footprint->Bodies() )
            addExtruded( footprint, *body, index, aLosses );

        for( const FP_3DMODEL& model : footprint->Models() )
        {
            if( model.m_Filename.IsEmpty() )
                continue;

            if( model.m_Scale.x != 1.0 || model.m_Scale.y != 1.0 || model.m_Scale.z != 1.0 )
                aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_SCALE_NOT_ONE )]++;

            if( !model.m_Show )
                aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::HIDDEN_MODEL )]++;

            std::string modelId;
            wxString    modelName = model.m_Filename;
            bool        isLinkLeftOut = false;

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
                        modelId = registerModel( std::string( embeddedName.utf8_str() ), copy.decompressedData );
                        modelName = embeddedName;
                    }
                }

                if( modelId.empty() )
                {
                    aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::EMBEDDED_MODEL_FILE_MISSING )]++;
                    continue;
                }
            }
            else
            {
                const LINKED_MODEL& linked = findLinkedModel( model.m_Filename, aLosses );

                if( linked.m_id.empty() )
                {
                    isLinkLeftOut = true;
                }
                else
                {
                    modelId = linked.m_id;
                    modelName = linked.m_name;
                }
            }

            // The reader turns the placement of a body into the offset and rotation of a model; this is its inverse
            double offsetX = model.m_Offset.x;
            double offsetY = model.m_Offset.y;
            RotatePoint( &offsetX, &offsetY, -orientation );

            if( isFlipped )
                offsetY = -offsetY;

            const VECTOR2I bodyPosition = isLinkLeftOut
                                                  ? footprintPosition
                                                  : VECTOR2I( footprintPosition.x + pcbIUScale.mmToIU( offsetX ),
                                                              footprintPosition.y - pcbIUScale.mmToIU( offsetY ) );

            // The record as Altium writes a 3D body that places a model: the property bag in Altium's order, then
            // the outline of the body, a count and that many points of two doubles in internal units. A body with
            // no outline list sends Altium's reader into an allocation of whatever follows (GPC_MALLOC).
            const double modelRotationZ = orientation.AsDegrees() - model.m_Rotation.z;

            std::string identifier;

            if( !isLinkLeftOut )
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
                    + "|TEXTUREROTATION=" + delphiExponent( isLinkLeftOut ? 0.0 : modelRotationZ ) + "|MODELID="
                    + ( modelId.empty() ? guidText( "linked" + std::string( modelName.utf8_str() ) ) : modelId )
                    + "|MODEL.CHECKSUM=0|MODEL.EMBED=" + ( isLinkLeftOut ? "FALSE" : "TRUE" )
                    + ( isLinkLeftOut ? std::string( "|MODEL.NAME=" ) : textProperty( "MODEL.NAME", modelName ) );

            properties += "|MODEL.2D.X=" + milText( shiftedX( bodyPosition.x ) )
                          + "|MODEL.2D.Y=" + milText( -shiftedY( bodyPosition.y ) );
            properties += "|MODEL.2D.ROTATION=0.000";

            if( isLinkLeftOut )
            {
                // The body as Altium keeps it, an extruded outline (MODELTYPE=0) with no model and no placement
                properties += "|MODEL.3D.ROTX=0.000|MODEL.3D.ROTY=0.000|MODEL.3D.ROTZ=0.000|MODEL.3D.DZ=0mil"
                              "|MODEL.MODELTYPE=0|MODEL.EXTRUDED.MINZ=0mil|MODEL.EXTRUDED.MAXZ="
                              + milText( footprint->GetHeight() );
            }
            else
            {
                properties += "|MODEL.3D.ROTX=" + degreesText( -model.m_Rotation.x );
                properties += "|MODEL.3D.ROTY=" + degreesText( -model.m_Rotation.y );
                properties += "|MODEL.3D.ROTZ=" + degreesText( modelRotationZ );
                properties += "|MODEL.3D.DZ=" + milText( pcbIUScale.mmToIU( model.m_Offset.z ) );
                properties += "|MODEL.MODELTYPE=1|MODEL.MODELSOURCE=Undefined";
            }

            const std::vector<VECTOR2I> outline = BodyOutline( footprint );

            addRecord( properties, outline, index );
        }
    }

    /**
     * A footprint's extruded 3D body as Altium's extruded body: its outline, from where to where above the board, and
     * its color (MODELTYPE=0, no model and no placement).
     */
    void addExtruded( const FOOTPRINT* aFootprint, const PCB_3D_BODY& aBody, uint16_t aIndex,
                      std::map<wxString, int>& aLosses )
    {
        const EXTRUDED_3D_BODY& body = *aBody.GetExtruded();
        SHAPE_POLY_SET          outlines;

        // An outline of the body's own is written as it is held: a ring-shaped one is a single outline with a slit, as
        // in Altium's files, which simplifying would turn into a hole
        if( body.HasOwnOutline() )
        {
            // In the footprint's frame, where it still has its holes
            outlines = body.m_outline;

            // Altium's record holds one ring, so a hole is joined to its outline by a slit
            if( outlines.HasHoles() )
                outlines.Fracture();

            for( int i = 0; i < outlines.VertexCount(); i++ )
                outlines.SetVertex( i, aFootprint->GetTransform().Apply( outlines.CVertex( i ) ) );
        }
        else if( GetBodyOutline( aFootprint, &aBody, outlines ) )
        {
            outlines.Fracture();
        }
        else
        {
            aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::EXTRUDED_BODY_WITHOUT_OUTLINE )]++;
            return;
        }

        if( !body.m_show )
            aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::HIDDEN_MODEL )]++;

        if( body.m_offset != VECTOR3D( 0, 0, 0 ) || body.m_rotation != VECTOR3D( 0, 0, 0 )
            || body.m_scale != VECTOR3D( 1, 1, 1 ) )
        {
            aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::EXTRUDED_BODY_PLACEMENT )]++;
        }

        if( body.m_material != EXTRUSION_MATERIAL::PLASTIC )
            aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::EXTRUDED_BODY_MATERIAL )]++;

        const KIGFX::COLOR4D color = body.m_color == KIGFX::COLOR4D::UNSPECIFIED
                                             ? EXTRUDED_3D_BODY::GetDefaultColor( body.m_material )
                                             : body.m_color;

        // A Windows color: red in the low byte, blue in the third
        const int windowsColor =
                KiROUND( color.r * 255 ) | KiROUND( color.g * 255 ) << 8 | KiROUND( color.b * 255 ) << 16;

        for( int i = 0; i < outlines.OutlineCount(); i++ )
        {
            const SHAPE_LINE_CHAIN& chain = outlines.COutline( i );
            std::vector<VECTOR2I>   outline;

            for( int k = 0; k < chain.PointCount(); k++ )
                outline.push_back( altiumPoint( chain.CPoint( k ) ) );

            std::string properties =
                    "V7_LAYER=MECHANICAL1|NAME= |KIND=0|SUBPOLYINDEX=-1|UNIONINDEX=0|ARCRESOLUTION=0.5mil"
                    "|ISSHAPEBASED=FALSE|CAVITYHEIGHT=0mil|STANDOFFHEIGHT="
                    + milText( body.m_standoff ) + "|OVERALLHEIGHT=" + milText( body.m_height ) + "|BODYPROJECTION="
                    + ( aFootprint->IsFlipped() ? "1" : "0" ) + "|ARCRESOLUTION=0.5mil|BODYCOLOR3D="
                    + std::to_string( windowsColor ) + "|BODYOPACITY3D=" + fmt::format( "{:.3f}", color.a )
                    + "|IDENTIFIER=|TEXTURE=|TEXTURECENTERX=0mil|TEXTURECENTERY=0mil|TEXTURESIZEX=0mil"
                      "|TEXTURESIZEY=0mil|TEXTUREROTATION="
                    + delphiExponent( 0.0 ) + "|MODELID=" + guidText( "extruded" + std::to_string( m_bodyCount ) )
                    + "|MODEL.CHECKSUM=0|MODEL.EMBED=FALSE|MODEL.NAME=|MODEL.2D.X="
                    + milText( shiftedX( aFootprint->GetPosition().x ) )
                    + "|MODEL.2D.Y=" + milText( -shiftedY( aFootprint->GetPosition().y ) )
                    + "|MODEL.2D.ROTATION=0.000|MODEL.3D.ROTX=0.000|MODEL.3D.ROTY=0.000|MODEL.3D.ROTZ=0.000"
                      "|MODEL.3D.DZ=0mil|MODEL.MODELTYPE=0|MODEL.EXTRUDED.MINZ="
                    + milText( body.m_standoff ) + "|MODEL.EXTRUDED.MAXZ=" + milText( body.m_height );

            addRecord( properties, outline, aIndex );
        }
    }

    /// One body record of \a aProperties and \a aOutline on component \a aIndex
    void addRecord( const std::string& aProperties, const std::vector<VECTOR2I>& aOutline, uint16_t aIndex )
    {
        BYTES body;
        commonHeader( body, ALTIUM_FIRST_MECHANICAL, FLAGS_SAVED_UNLOCKED, 0xFFFF, aIndex );
        body.U8( 0 ).U8( 0 ).U8( 0 ).U8( 0 ).U8( 0 );
        body.Raw( propertyBlock( aProperties ) );
        body.U32( static_cast<uint32_t>( aOutline.size() ) );

        for( const VECTOR2I& point : aOutline )
            body.F64( point.x ).F64( point.y );

        m_bodies.U8( 12 ).Block( body.Data() );
        m_bodyCount++;
    }

    /**
     * The outline of a body on \a aFootprint, in Altium's coordinates, which Altium draws hatched on the body's
     * mechanical layer (#943). Altium keeps an outline in the order it was drawn and takes either turn; this one
     * runs anticlockwise (Altium's y up), as the rectangle this writer wrote before always did.
     *
     * It is the largest outline of the courtyard drawn on the footprint's own side, its shapes chained as KiCad
     * chains a courtyard (arcs as points within 0.005 mm). It is built here rather than taken from
     * FOOTPRINT::GetCourtyard, which shrinks the courtyard by that 0.005 mm so that touching courtyards pass DRC.
     * A footprint with no courtyard there takes the rectangle of FOOTPRINT::GetBoundingBox( false ): its pads,
     * zones and graphic shapes on every layer but the Cmts, Dwgs and Eco user layers, without texts, fields or
     * dimensions; a box with no width or height is widened by 0.5 mm on each side.
     */
    static std::vector<VECTOR2I> BodyOutline( const FOOTPRINT* aFootprint )
    {
        std::vector<VECTOR2I> points;

        const PCB_LAYER_ID      side = aFootprint->IsFlipped() ? B_CrtYd : F_CrtYd;
        std::vector<PCB_SHAPE*> shapes;

        for( BOARD_ITEM* item : aFootprint->GraphicalItems() )
        {
            if( item->Type() == PCB_SHAPE_T && item->GetLayer() == side )
                shapes.push_back( static_cast<PCB_SHAPE*>( item ) );
        }

        SHAPE_POLY_SET courtyard;

        if( !shapes.empty()
            && !ConvertOutlineToPolygon( shapes, courtyard, pcbIUScale.mmToIU( 0.005 ), pcbIUScale.mmToIU( 0.02 ), true,
                                         nullptr ) )
        {
            courtyard.RemoveAllContours();
        }

        int    largest = -1;
        double largestArea = 0.0;

        for( int i = 0; i < courtyard.OutlineCount(); i++ )
        {
            const double area = courtyard.COutline( i ).Area();

            if( courtyard.COutline( i ).PointCount() >= 3 && area > largestArea )
            {
                largest = i;
                largestArea = area;
            }
        }

        if( largest >= 0 )
        {
            const SHAPE_LINE_CHAIN& chain = courtyard.COutline( largest );

            for( int i = 0; i < chain.PointCount(); i++ )
            {
                const VECTOR2I point = altiumPoint( chain.CPoint( i ) );

                if( points.empty() || points.back() != point )
                    points.push_back( point );
            }

            if( points.size() > 1 && points.front() == points.back() )
                points.pop_back();
        }

        if( points.size() < 3 )
        {
            BOX2I box = aFootprint->GetBoundingBox( false );

            if( !box.GetWidth() || !box.GetHeight() )
                box.Inflate( pcbIUScale.mmToIU( 0.5 ) );

            const VECTOR2I low = altiumPoint( VECTOR2I( box.GetLeft(), box.GetBottom() ) );
            const VECTOR2I high = altiumPoint( VECTOR2I( box.GetRight(), box.GetTop() ) );

            return { VECTOR2I( high.x, low.y ), VECTOR2I( high.x, high.y ), VECTOR2I( low.x, high.y ),
                     VECTOR2I( low.x, low.y ) };
        }

        // anticlockwise with y up: the shoelace sum is positive
        double twiceArea = 0.0;

        for( size_t i = 0; i < points.size(); i++ )
        {
            const VECTOR2I& a = points[i];
            const VECTOR2I& b = points[( i + 1 ) % points.size()];
            twiceArea += static_cast<double>( a.x ) * b.y - static_cast<double>( b.x ) * a.y;
        }

        if( twiceArea < 0 )
            std::reverse( points.begin(), points.end() );

        return points;
    }

    /// The model of \a aName with \a aData: the id it has in the list of models, which it joins if it is not there
    std::string registerModel( const std::string& aName, const std::vector<char>& aData )
    {
        auto key = std::make_pair( aName, std::string( aData.begin(), aData.end() ) );
        auto found = m_modelIndex.find( key );

        if( found == m_modelIndex.end() )
        {
            const int number = static_cast<int>( m_models.size() );
            m_models.push_back( { aName, guidText( "model" + aName + std::to_string( number ) ), aData } );
            found = m_modelIndex.emplace( key, number ).first;
        }

        return m_models[found->second].id;
    }

    /// The bytes of the file at \a aPath
    static bool readFile( const wxString& aPath, std::vector<char>& aContent )
    {
        std::ifstream file( aPath.fn_str(), std::ios::binary );

        if( !file )
            return false;

        aContent.assign( std::istreambuf_iterator<char>( file ), std::istreambuf_iterator<char>() );
        return !aContent.empty();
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

private:
    /// What a link resolved to: the model's id and file name, or no id if it names no STEP file that is there
    struct LINKED_MODEL
    {
        std::string m_id;
        wxString    m_name;
    };

    /// The model \a aLink names, read and listed the first time a footprint asks for it
    const LINKED_MODEL& findLinkedModel( const wxString& aLink, std::map<wxString, int>& aLosses )
    {
        auto [found, isNew] = m_linkedModels.try_emplace( aLink );

        if( isNew )
        {
            std::vector<char> content;
            const wxString    path = findStepFile( aLink );

            if( !path.IsEmpty() && readFile( path, content ) )
            {
                found->second.m_name = wxFileName( path ).GetFullName();
                found->second.m_id = registerModel( std::string( found->second.m_name.utf8_str() ), content );
            }
            else
            {
                aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND )]++;
            }
        }

        return found->second;
    }

    /**
     * The path of the STEP file of \a aLink, or nothing, found as the STEP exporter finds it. Altium takes STEP, not
     * VRML, so a model linked as a .wrl is looked for as a .step or .stp of the same name (#968).
     */
    wxString findStepFile( const wxString& aLink )
    {
        std::vector<wxString> candidates;
        const wxString        extension = aLink.AfterLast( '.' ).Lower();

        if( extension == wxS( "wrl" ) || extension == wxS( "wrz" ) )
        {
            const wxString stem = aLink.BeforeLast( '.' );
            candidates = { stem + wxS( ".step" ), stem + wxS( ".stp" ) };
        }
        else
        {
            candidates = { aLink };
        }

        for( const wxString& candidate : candidates )
        {
            const wxString candidateExtension = candidate.AfterLast( '.' ).Lower();

            if( candidateExtension != wxS( "step" ) && candidateExtension != wxS( "stp" ) )
                continue;

            const wxString path = m_resolver.ResolvePath( candidate, wxEmptyString, {} );

            if( !path.IsEmpty() && wxFileName::FileExists( path ) )
                return path;
        }

        return wxString();
    }

    FILENAME_RESOLVER                m_resolver;
    std::map<wxString, LINKED_MODEL> m_linkedModels;
};

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_MODEL_BODIES_H
