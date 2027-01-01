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

#include <cstdint>
#include <string>
#include <vector>


namespace ALTIUM_PCB_WRITING
{

std::string minimumWidthText( int aWidth )
{
    return aWidth > 0 ? milText( aWidth ) : "0.0001mil";
}


std::string outlineClearanceProperties( int aGap )
{
    std::string properties = "|GAP=" + milText( aGap ) + "|GENERICCLEARANCE=" + milText( aGap )
                             + "|IGNOREPADTOPADCLEARANCEINFOOTPRINT=FALSE|OBJECTCLEARANCES=";

    for( const char* object : { "Arc", "Track", "SMDPad", "THPad", "Via", "Fill", "Poly", "Region", "Text" } )
    {
        if( object != std::string( "Arc" ) )
            properties += ";";

        properties += std::string( "ClearanceObj_" ) + object + "-ClearanceObj_SplitContinuation:0";
    }

    return properties;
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
