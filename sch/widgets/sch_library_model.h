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
#ifndef SCH_LIBRARY_MODEL_H
#define SCH_LIBRARY_MODEL_H

#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

class LIB_SYMBOL;

/**
 * What the SCH Library panel of the symbol editor lists (Altium-style note, 5.21): the symbols of a library, each with
 * its Design Item ID (the symbol's name) and its description. The panel asks these and keeps nothing of the answers, so
 * the list is built and tested with no window.
 */

/// One row of the symbols list.
struct SCH_LIBRARY_SYMBOL_ROW
{
    wxString m_designItemId; ///< the symbol's name in its library
    wxString m_description;  ///< on one line: line breaks become spaces
};

/// The list's row for \a aSymbol.
SCH_LIBRARY_SYMBOL_ROW SchLibrarySymbolRow( const LIB_SYMBOL& aSymbol );

/// The rows for \a aSymbols in the order the list shows them: by Design Item ID, numbers in names compared as numbers
/// and case ignored, as the library tree sorts them.
std::vector<SCH_LIBRARY_SYMBOL_ROW> SchLibrarySymbolRows( const std::vector<const LIB_SYMBOL*>& aSymbols );

/// The names of the list's columns, in order.
std::vector<wxString> SchLibrarySymbolColumns();

#endif // SCH_LIBRARY_MODEL_H
