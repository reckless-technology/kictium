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

#include <sch_io/altium/altium_schematic_links.h>

#include <sch_io/altium/altium_writer_common.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_symbol.h>
#include <schematic.h>

#include <map>
#include <tuple>


using namespace ALTIUM_WRITING;


ALTIUM_UNIQUE_IDS AltiumSchematicIds( const SCHEMATIC& aSchematic )
{
    std::vector<KIID> objects;
    std::vector<KIID> tops;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        // a top sheet has no sheet symbol of the design's
        if( path.size() == 1 && path.LastScreen() )
            tops.push_back( path.Last()->m_Uuid );

        if( path.size() > 1 )
            objects.push_back( path.Last()->m_Uuid );

        if( const SCH_SCREEN* screen = path.LastScreen() )
        {
            for( const SCH_ITEM* symbol : screen->Items().OfType( SCH_SYMBOL_T ) )
                objects.push_back( symbol->m_Uuid );
        }
    }

    ALTIUM_UNIQUE_IDS ids( objects );

    // several are written below one sheet, which the export adds
    if( tops.size() > 1 )
        ids.AddTopSheets( tops );

    return ids;
}


wxString AltiumPathOf( const SCH_SHEET_PATH& aSheet, const KIID& aSymbol, const ALTIUM_UNIQUE_IDS& aIds )
{
    wxString path;

    const size_t first = !aSheet.empty() && aIds.IsTopSheet( aSheet.at( 0 )->m_Uuid ) ? 0 : 1;

    for( size_t level = first; level < aSheet.size(); level++ )
        path << '\\' << aIds.IdOf( aSheet.at( level )->m_Uuid );

    path << '\\' << aIds.IdOf( aSymbol );
    return path;
}


/// What the schematic documents say of a part, in the words their records have
static ALTIUM_PART_SOURCE partSource( const SCH_SYMBOL& aSymbol )
{
    ALTIUM_PART_SOURCE source;
    const wxString     library = aSymbol.GetLibId().GetLibNickname().wx_str();

    if( !library.IsEmpty() )
        source.m_library = altiumStringValue( library + wxS( ".SchLib" ) );

    source.m_componentKind = altiumComponentKind( aSymbol );
    source.m_symbol = altiumStringValue( altiumLibraryReference( aSymbol ) );
    source.m_description = altiumStringValue( UnescapeString( aSymbol.GetField( FIELD_T::DESCRIPTION )->GetText() ) );

    std::vector<SCH_FIELD*> fields;

    for( const SCH_FIELD& field : aSymbol.GetFields() )
        fields.push_back( const_cast<SCH_FIELD*>( &field ) );

    for( const auto& [name, field] : altiumParametersOf( fields ) )
    {
        source.m_parameters.emplace_back(
                altiumStringValue( UnescapeString( name ) ),
                altiumStringValue( altiumSpecialText( altiumParameterValue( UnescapeString( field->GetText() ) ) ) ) );
    }

    return source;
}


ALTIUM_BOARD_LINKS AltiumBoardLinks( const SCHEMATIC& aSchematic )
{
    struct UNIT
    {
        SCH_SHEET_PATH m_sheet;
        KIID           m_symbol;
        int            m_number;
    };

    const ALTIUM_UNIQUE_IDS ids = AltiumSchematicIds( aSchematic );

    // by designator, which is what makes units one part
    std::map<wxString, std::vector<UNIT>> parts;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        const SCH_SCREEN* screen = path.LastScreen();

        if( !screen )
            continue;

        for( const SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL* symbol = static_cast<const SCH_SYMBOL*>( item );
            wxString          reference = symbol->GetRef( &path, false );

            // power symbols and the like are no parts of the board
            if( reference.StartsWith( wxS( "#" ) ) )
                continue;

            // one with no number is a part of its own
            if( symbol->GetUnitCount() <= 1 || reference.EndsWith( wxS( "?" ) ) )
                reference = path.PathAsString() + symbol->m_Uuid.AsString();

            parts[reference].push_back( { path, symbol->m_Uuid, symbol->GetUnitSelection( &path ) } );
        }
    }

    ALTIUM_BOARD_LINKS links;

    for( auto& [reference, units] : parts )
    {
        // the same units at every export, whatever order the screen keeps its symbols in
        std::stable_sort( units.begin(), units.end(),
                          []( const UNIT& aFirst, const UNIT& aSecond )
                          {
                              return std::tie( aFirst.m_number, aFirst.m_symbol )
                                     < std::tie( aSecond.m_number, aSecond.m_symbol );
                          } );

        const wxString part = AltiumPathOf( units.front().m_sheet, units.back().m_symbol, ids );

        for( const SCH_ITEM* item : units.front().m_sheet.LastScreen()->Items().OfType( SCH_SYMBOL_T ) )
        {
            if( item->m_Uuid == units.front().m_symbol )
                links.m_sources[part] = partSource( *static_cast<const SCH_SYMBOL*>( item ) );
        }

        for( const UNIT& unit : units )
        {
            KIID_PATH footprint( unit.m_sheet.PathAsString() );
            footprint.push_back( unit.m_symbol );
            links.m_parts[footprint.AsString()] = part;
        }
    }

    return links;
}
