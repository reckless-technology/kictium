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


#ifndef SPICE_NAME_CODEC_H
#define SPICE_NAME_CODEC_H

#include <string>

#include <wx/string.h>

/**
 * Names for ngspice in ASCII (#1297).  ngspice turns every byte above 127 of a node or device name into an underscore,
 * so that different names become one node, and under a character set which is not UTF-8 it changes the case of single
 * bytes and then refuses the whole circuit.  Each such character goes to ngspice as "__u<hexadecimal code point>_" and
 * comes back as itself.  All text is UTF-8.
 *
 * A net name may also hold characters which ngspice reads as its own in a circuit line or a command: { ; = ' " and the
 * second slash of "//" (#1305).  They go the same way, but only in net names, by EncodeNetName().  Text of a name which
 * reads as such a sequence, or would once what follows it is written as one, has its first underscore written as one,
 * so that no two names become one.
 */
namespace SPICE_NAME_CODEC
{
std::string Encode( const std::string& aText );

std::string Decode( const std::string& aText );

/// A net name as a circuit line holds it; characters beyond ASCII are left for EncodeCircuitLine()
std::string EncodeNetName( const std::string& aName );

/// A net's name, or the name of a vector which holds one, as ngspice knows it
std::string EncodeVectorName( const std::string& aName );

/// One line of a circuit: file names, which ngspice opens as they are written, are left alone
std::string EncodeCircuitLine( const std::string& aLine );

/// A command for ngspice: one which takes a file name is left alone
std::string EncodeCommand( const std::string& aCommand );

/**
 * ngspice reads an included file by itself, so a name there would not match the encoded one of the line which uses it.
 * For an ".include" or ".lib" line whose file, or one which that includes, has such names, write encoded copies into
 * @p aCopyDir and return the line naming the copy.  Relative paths in a copy are made absolute.  Any other line, and
 * the line of a library which needs no copy, is returned as it is.
 */
std::string EncodeInclude( const std::string& aLine, const wxString& aCopyDir );
} // namespace SPICE_NAME_CODEC

#endif // SPICE_NAME_CODEC_H
