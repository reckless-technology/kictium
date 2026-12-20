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

#include "altium_pcb_rule_records.h"

#include "altium_pcb_writing.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <board.h>
#include <fast_float/fast_float.h>

#include <wx/filename.h>

namespace ALTIUM_PCB_WRITING
{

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

} // namespace ALTIUM_PCB_WRITING
