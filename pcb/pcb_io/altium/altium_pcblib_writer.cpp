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

#include "altium_pcblib_writer.h"

#include "altium_pcb_writing.h"
#include "altium_pcb_layer_plan.h"
#include "altium_pcb_primitive_writer.h"
#include "altium_pcb_model_bodies.h"
#include "altium_pcb_losses.h"

#include <cstdint>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <board.h>
#include <filename_resolver.h>
#include <footprint.h>
#include <io/altium/compound_file_writer.h>
#include <ki_exception.h>
#include <geometry/eda_angle.h>
#include <layer_ids.h>
#include <math/vector2d.h>
#include <pgm_base.h>

#include <wx/string.h>


using namespace ALTIUM_PCB_WRITING;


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
        collectLayers( *footprint, usedLayers, false ); // a library writes no designator or comment

    LAYER_PLAN plan( usedLayers );
    WRITER     writer( m_losses, plan );

    if( plan.UndeclaredPairs() > 0 )
        m_losses[AltiumPcbLossText( ALTIUM_PCB_LOSS::LAYER_PAIR_NOT_DECLARED )] += plan.UndeclaredPairs();

    COMPOUND_FILE_WRITER file;
    MODEL_BODIES         modelBodies;

    // The file of a footprint's model, found as the STEP exporter finds it; Altium takes STEP, not VRML, so a model
    // named as a .wrl is looked for as a .step or .stp of the same name (#968)
    FILENAME_RESOLVER resolver;
    resolver.Set3DConfigDir( wxT( "" ) );
    resolver.SetProgramBase( &Pgm() );

    if( !aFootprints.empty() && aFootprints.front()->GetBoard() )
        resolver.SetProject( aFootprints.front()->GetBoard()->GetProject() );

    const MODEL_BODIES::FILE_FINDER findStepFile = [&resolver]( const FOOTPRINT& aFootprint, const wxString& aName )
    {
        std::vector<const EMBEDDED_FILES*> embeddedFilesStack;

        if( aFootprint.GetBoard() )
            embeddedFilesStack.push_back( aFootprint.GetBoard()->GetEmbeddedFiles() );

        embeddedFilesStack.push_back( aFootprint.GetEmbeddedFiles() );

        std::vector<wxString> candidates;
        const wxString        extension = aName.AfterLast( '.' ).Lower();

        if( extension == wxS( "wrl" ) || extension == wxS( "wrz" ) )
        {
            const wxString stem = aName.BeforeLast( '.' );
            candidates = { stem + wxS( ".step" ), stem + wxS( ".stp" ) };
        }
        else
        {
            candidates = { aName };
        }

        for( const wxString& candidate : candidates )
        {
            const wxString candidateExtension = candidate.AfterLast( '.' ).Lower();

            if( candidateExtension != wxS( "step" ) && candidateExtension != wxS( "stp" ) )
                continue;

            const wxString path = resolver.ResolvePath( candidate, wxEmptyString, embeddedFilesStack );

            if( !path.IsEmpty() && wxFileName::FileExists( path ) )
                return path;
        }

        return wxString();
    };

    try
    {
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
            properties += plan.LayerTable( 2, nullptr );
            properties += layerStack.Sets( true );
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
                table += "Name=" + toShortLatin1( footprint->GetFPID().GetLibItemName().wx_str() )
                         + "|Pad Count=" + std::to_string( footprint->Pads().size() )
                         + "|Height=0|Description=" + toShortLatin1( footprint->GetLibDescription() ) + "\r\n";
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

        file.AddStream( "Library/EmbeddedFonts", BYTES().U32( 0 ).Data() );

        for( const char* storage : { "Library/ModelsNoEmbed", "Library/Textures" } )
        {
            file.AddStorage( storage );
            file.AddStream( std::string( storage ) + "/Header", BYTES().U32( 0 ).Data() );
            file.AddStream( std::string( storage ) + "/Data", std::vector<uint8_t>() );
        }

        // The footprints and models, whose names, records and contents also seed the library's identifiers
        std::string identitySeed = "library";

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
                modelBodies.Add( &footprint, 0xFFFF, m_losses, findStepFile );
                std::vector<uint8_t> bodies = modelBodies.TakeBodies( bodyCount );
                data.insert( data.end(), bodies.begin(), bodies.end() );
                count += bodyCount;
            }


            file.AddStorage( keys[i] );
            file.AddStream( keys[i] + "/Header", BYTES().U32( static_cast<uint32_t>( count ) ).Data() );

            std::string parameters = "|PATTERN=" + toShortLatin1( name ) + "|HEIGHT=0mil";

            if( !isLatin1( name ) )
            {
                std::string codes;

                for( wxUniChar character : name )
                    codes += ( codes.empty() ? "" : "," ) + std::to_string( character.GetValue() );

                parameters += "|UNICODE=EXISTS|UNICODE__PATTERN=" + codes;
            }

            wxString description = footprint.GetLibDescription();
            parameters += isLatin1( description ) ? "|DESCRIPTION=" + toShortLatin1( description )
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
            identitySeed += "/" + keys[i] + "/" + std::string( data.begin(), data.end() );
        }

        file.AddStorage( "Library/Models" );
        file.AddStream( "Library/Models/Header",
                        BYTES().U32( static_cast<uint32_t>( modelBodies.m_models.size() ) ).Data() );
        file.AddStream( "Library/Models/Data", modelBodies.ModelRecords() );

        for( size_t i = 0; i < modelBodies.m_models.size(); i++ )
        {
            const MODEL_ENTRY& model = modelBodies.m_models[i];

            file.AddStream( "Library/Models/" + std::to_string( i ), zlibCompress( model.data ) );
            identitySeed += "/model/" + model.name + "/" + std::string( model.data.begin(), model.data.end() );
        }

        // The pad and via library: Altium names it <Local> and gives every library a GUID of its own
        file.AddStorage( "Library/PadViaLibrary" );
        file.AddStream( "Library/PadViaLibrary/Header", BYTES().U32( 0 ).Data() );
        file.AddStream( "Library/PadViaLibrary/Data",
                        propertyBlock( "|PADVIALIBRARY.LIBRARYID=" + guidText( identitySeed + "/padvialibrary" )
                                       + "|PADVIALIBRARY.LIBRARYNAME=<Local>|PADVIALIBRARY.DISPLAYUNITS=1" ) );

        // FileHeader: the title, the format's version and the library's own identifier. Altium gives a library it
        // opens a new identifier, and marks it modified, when one already open has the same, so each library needs
        // its own: it is made from the footprints and models, and only a library with the same gets the same (#983)
        {
            BYTES header;
            header.U32( 27 ).U8( 27 );
            const std::string title = "PCB 6.0 Binary Library File";
            header.Raw( reinterpret_cast<const uint8_t*>( title.data() ), title.size() );
            header.F64( 5.01 );
            const std::string identifier = uniqueIdText( identitySeed );
            // Altium writes the length of the text here, as it does before the title, and not the length of the block
            header.U32( static_cast<uint32_t>( identifier.size() ) );
            header.U8( static_cast<uint32_t>( identifier.size() ) );
            header.Raw( reinterpret_cast<const uint8_t*>( identifier.data() ), identifier.size() );
            file.AddStream( "FileHeader", header.Data() );
        }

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
