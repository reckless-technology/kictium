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
#ifndef DESTINATION_LIBRARY_H
#define DESTINATION_LIBRARY_H

#include <functional>
#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

/**
 * What Copy Component and Move Component offer and ask (Altium-style note, #symbol-editor): the libraries a symbol can
 * go to, as the Destination Library dialog lists them, and Move's question. Kept apart from the dialog so it is tested
 * with no window.
 */

/// A library the Destination Library dialog lists: Altium's Document Name and Document Path.
struct DESTINATION_LIBRARY
{
    wxString m_name; ///< the library's nickname
    wxString m_path; ///< its file or folder; empty when the table's entry cannot be resolved
};

/**
 * The libraries a symbol of \a aSourceLibrary can be copied or moved to: every library in \a aLibraries that can be
 * written, but the source itself (a copy within a library is Duplicate Component), sorted by name with case ignored.
 */
std::vector<DESTINATION_LIBRARY>
DestinationLibraries( const std::vector<wxString>& aLibraries, const wxString& aSourceLibrary,
                      const std::function<bool( const wxString& aLibrary )>&     aIsReadOnly,
                      const std::function<wxString( const wxString& aLibrary )>& aPathOf );

/**
 * Move's question before it starts: the component and both libraries named, and what happens to the source. Move saves
 * the whole destination library, so when \a aIsDestinationModified it also says the destination's unsaved changes are
 * saved with it.
 */
wxString MoveComponentPrompt( const wxString& aSymbolName, const wxString& aSourceLibrary,
                              const wxString& aDestinationLibrary, bool aIsDestinationModified );

#endif // DESTINATION_LIBRARY_H
