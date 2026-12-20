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

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <footprint.h>
#include <geometry/eda_angle.h>
#include <math/vector2d.h>
#include <fmt/format.h>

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
                aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::MODEL_SCALE_NOT_ONE )]++;

            if( !model.m_Show )
                aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::HIDDEN_MODEL )]++;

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
                    aLosses[AltiumPcbLossText( ALTIUM_PCB_LOSS::EMBEDDED_MODEL_FILE_MISSING )]++;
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

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_MODEL_BODIES_H
