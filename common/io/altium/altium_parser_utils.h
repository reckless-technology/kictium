/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2020-2021 Thomas Pointhuber <thomas.pointhuber@gmx.at>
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

#ifndef ALTIUM_PARSER_UTILS_H
#define ALTIUM_PARSER_UTILS_H

#include <map>

#include <string_utils.h>
#include <lib_id.h>

#include <iostream>
#include <math/vector2d.h>
#include <set>

LIB_ID AltiumToKiCadLibID( const wxString& aLibName, const wxString& aLibReference );

wxString AltiumPropertyToKiCadString( const wxString& aString );

/**
 * Escape the KiCad variables and expressions in literal Altium text, which Altium shows as typed.
 */
wxString AltiumEscapeTextVars( const wxString& aText );

/**
 * Convert the special strings in Altium schematic text to KiCad variables.
 *
 * Literal text is escaped, since Altium shows a ${ or @{ in it as typed.
 *
 * @param[out] aUnmapped, when not null, collects each variable that is not an override.
 */
wxString AltiumSchSpecialStringsToKiCadVariables( const wxString&                     aString,
                                                  const std::map<wxString, wxString>& aOverrides,
                                                  std::set<wxString>*                 aUnmapped = nullptr );

/**
 * Convert the special strings in Altium PCB text to KiCad variables.
 *
 * A name is a special string where Altium has one of that name of its own, the overrides name it, or the project has
 * a parameter of it; any other stays as written, its point and quotes included, as Altium keeps and shows it.
 *
 * @param aParameters the names of the Altium project's parameters, in capitals.
 * @param[out] aUnmapped, when not null, collects each variable that is not an override, which KiCad
 *             cannot resolve by itself.
 * @param[out] aHasKeptName, when not null, is set where a name was kept as written.
 */
wxString AltiumPcbSpecialStringsToKiCadStrings( const wxString& aString, const std::map<wxString, wxString>& aOverrides,
                                                const std::set<wxString>& aParameters = {},
                                                std::set<wxString>* aUnmapped = nullptr, bool* aHasKeptName = nullptr );

/// Whether Altium has a PCB special string of this name (without its point) of its own
bool IsAltiumPcbSpecialString( const wxString& aName );

/**
 * Write KiCad's text variables as Altium's special strings, the reverse of the above: a whole text as ".NAME", one
 * within a text as "'.NAME'".  Only a name of capitals, digits and underscores is one: Altium's names have no case,
 * so another would not come back as written.
 *
 * @param aNeedParameter takes the names written which are none of Altium's own special strings: Altium fills one in
 *                       only if its project has a parameter of that name.
 */
wxString AltiumPcbKiCadStringsToSpecialStrings( const wxString& aString, std::set<wxString>* aNeedParameter = nullptr );

wxString AltiumPinNamesToKiCad( wxString& aString );

/**
 * Convert an Altium pin designator string to the equivalent KiCad pin number.
 *
 * Altium represents a pin that electrically ties multiple physical pads by placing all
 * designators in a single comma-separated string (e.g. "1,2,3" or "1, 2, 3").  KiCad
 * represents the same construct with stacked-pin bracket notation (e.g. "[1,2,3]").  The
 * input string is always stripped of surrounding whitespace; if it contains no comma it
 * is returned after that trim.
 */
wxString AltiumPinDesignatorToKiCad( const wxString& aDesignator );

VECTOR2I AltiumGetEllipticalPos( double aMajor, double aMinor, double aAngleRadians );
#endif //ALTIUM_PARSER_UTILS_H
