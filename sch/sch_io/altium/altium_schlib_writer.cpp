/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic library and the
 * binary pin record, re-implemented here from reading its SchLib writer.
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

#include "altium_schlib_writer.h"

#include <algorithm>
#include <array>
#include "altium_writer_common.h"

using namespace ALTIUM_WRITING;

std::vector<uint8_t> ALTIUM_SCHLIB_WRITER::Serialize( const std::vector<const LIB_SYMBOL*>& aSymbols ) const
{
    FONT_TABLE fonts( m_options.m_fontFace );

    m_losses.clear();

    std::vector<std::unique_ptr<SYMBOL_WRITER>> writers;

    for( const LIB_SYMBOL* symbol : aSymbols )
    {
        writers.push_back( std::make_unique<SYMBOL_WRITER>( *symbol, fonts, UnescapeString( symbol->GetName() ) ) );
        writers.back()->Build();

        for( const auto& [reason, count] : writers.back()->Losses() )
            m_losses[reason] += count;
    }

    // Storage keys: the name where it fits, and a SectionKeys stream where it does not
    std::vector<std::string> keys;
    COMPOUND_STORAGE_KEYS    keyMaker( { "FileHeader", "SectionKeys", "Storage" } );
    bool                     needsSectionKeys = false;

    for( const LIB_SYMBOL* symbol : aSymbols )
    {
        std::string key = keyMaker.KeyFor( UnescapeString( symbol->GetName() ) );

        if( wxString::FromUTF8( key.c_str() ) != UnescapeString( symbol->GetName() ) )
            needsSectionKeys = true;

        keys.push_back( key );
    }

    // The header: a font table and the components. Altium's weight is one more than the records of all the
    // components: 11 for its one-symbol reference library of 10 records, 21 for two symbols of 10 each
    size_t recordTotal = 1;

    for( const std::unique_ptr<SYMBOL_WRITER>& writer : writers )
        recordTotal += writer->RecordCount();

    TEXT_RECORD header( 0 );
    header.AddRaw( "HEADER", "Protel for Windows - Schematic Library Editor Binary File Version 5.0" );
    header.AddInt( "Weight", static_cast<int>( recordTotal ) );
    header.AddInt( "MinorVersion", 9 );
    header.AddRaw( "UniqueID", uniqueIdFor( "library" + std::to_string( aSymbols.size() ) ) );
    header.AddInt( "FontIdCount", static_cast<int>( fonts.Fonts().size() ) );

    for( size_t i = 0; i < fonts.Fonts().size(); i++ )
    {
        std::string              number = std::to_string( i + 1 );
        const ALTIUM_TEXT_STYLE& font = fonts.Fonts()[i];

        header.AddCoordinate( "Size" + number, font.m_cellHeight );

        if( !font.m_face.IsEmpty() )
            header.AddString( "FontName" + number, font.m_face );

        header.AddBool( "Italic" + number, font.m_isItalic );
        header.AddBool( "Bold" + number, font.m_isBold );
    }

    header.AddRaw( "UseMBCS", "T" );
    header.AddRaw( "IsBOC", "T" );
    header.AddRaw( "SheetStyle", "9" );
    header.AddRaw( "BorderOn", "T" );
    header.AddRaw( "SheetNumberSpaceSize", "12" );
    header.AddRaw( "AreaColor", "16317695" );
    header.AddRaw( "SnapGridOn", "T" );
    header.AddRaw( "SnapGridSize", "10" );
    header.AddRaw( "VisibleGridOn", "T" );
    header.AddRaw( "VisibleGridSize", "10" );
    header.AddRaw( "CustomX", "18000" );
    header.AddRaw( "CustomY", "18000" );
    header.AddRaw( "UseCustomSheet", "T" );
    header.AddRaw( "ReferenceZonesOn", "T" );
    header.AddRaw( "Display_Unit", "0" );
    header.AddInt( "CompCount", static_cast<int>( aSymbols.size() ) );

    for( size_t i = 0; i < aSymbols.size(); i++ )
    {
        std::string number = std::to_string( i );

        header.AddString( "LibRef" + number, UnescapeString( aSymbols[i]->GetName() ) );

        if( !aSymbols[i]->GetDescription().IsEmpty() )
            header.AddString( "CompDescr" + number, UnescapeString( aSymbols[i]->GetDescription() ) );

        header.AddInt( "PartCount" + number, std::max( 1, aSymbols[i]->GetUnitCount() ) + 1 );
    }

    COMPOUND_FILE_WRITER file;

    try
    {
        file.AddStream( "FileHeader", header.ToBlock() );

        if( needsSectionKeys )
        {
            TEXT_RECORD sectionKeys( 0 );
            sectionKeys.AddInt( "KeyCount", static_cast<int>( aSymbols.size() ) );

            for( size_t i = 0; i < aSymbols.size(); i++ )
            {
                sectionKeys.AddString( "LibRef" + std::to_string( i ), UnescapeString( aSymbols[i]->GetName() ) );
                sectionKeys.AddString( "SectionKey" + std::to_string( i ), wxString::FromUTF8( keys[i].c_str() ) );
            }

            file.AddStream( "SectionKeys", sectionKeys.ToBlock() );
        }

        for( size_t i = 0; i < aSymbols.size(); i++ )
        {
            file.AddStorage( keys[i] );
            file.AddStream( keys[i] + "/Data", writers[i]->Data() );

            std::vector<uint8_t> pinFractions = writers[i]->PinFractionStream();

            if( !pinFractions.empty() )
                file.AddStream( keys[i] + "/PinFrac", pinFractions );
        }

        TEXT_RECORD storage( 0 );
        storage.AddRaw( "HEADER", "Icon storage" );
        file.AddStream( "Storage", storage.ToBlock() );

        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


void ALTIUM_SCHLIB_WRITER::Write( const wxString& aFilePath, const std::vector<const LIB_SYMBOL*>& aSymbols ) const
{
    std::vector<uint8_t> buffer = Serialize( aSymbols );

    FILE* output = wxFopen( aFilePath, wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );

    size_t written = fwrite( buffer.data(), 1, buffer.size(), output );

    if( fclose( output ) != 0 || written != buffer.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), aFilePath ) );
}
