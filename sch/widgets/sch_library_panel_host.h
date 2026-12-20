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
#ifndef SCH_LIBRARY_PANEL_HOST_H
#define SCH_LIBRARY_PANEL_HOST_H

#include <vector>

#include <wx/string.h>

#include <libraries/library_revision.h>

class LIB_ID;
class LIB_SYMBOL;
class TOOL_ACTION;

/**
 * What the SCH Library panel (panel_sch_library.h) asks of the editor it sits in (#891): the symbol editor answers
 * (SYMBOL_EDIT_FRAME), and a test can answer instead, so the panel's logic runs with no editor. One method for each
 * thing the panel does, and no more.
 */
class SCH_LIBRARY_PANEL_HOST
{
public:
    virtual ~SCH_LIBRARY_PANEL_HOST() = default;

    /// Whether the library manager has the library
    virtual bool LibraryExists( const wxString& aNickname ) const = 0;

    /// The library's revision (#864): the library manager's hash of it, which changes when a symbol is added, deleted,
    /// renamed or edited. Compared only for equality
    virtual LIBRARY_REVISION LibraryRevision( const wxString& aNickname ) const = 0;

    /// The symbols of the library as the library manager has them, the ones edited and not yet saved included
    virtual std::vector<const LIB_SYMBOL*> LibrarySymbols( const wxString& aNickname ) const = 0;

    /// The symbol the editor works on: the library tree's selection, or the symbol on the canvas
    virtual LIB_ID TargetLibId() const = 0;

    /// Whether the editor has \a aId open from its library (not a symbol brought from a schematic)
    virtual bool IsEditing( const LIB_ID& aId ) const = 0;

    /// Open \a aId on the canvas, its first unit and body style; false when it could not be opened
    virtual bool LoadSymbol( const LIB_ID& aId ) = 0;

    /// Select \a aId in the library tree, which the editor's own commands act on
    virtual void SelectInLibraryTree( const LIB_ID& aId ) = 0;

    /// Run one of the editor's actions
    virtual void RunAction( const TOOL_ACTION& aAction ) = 0;

    /// Show the Properties panel if it is not shown
    virtual void ShowPropertiesPanel() = 0;

    /// Open the schematic editor, with the project's root sheet, if it is not open; false when it could not be opened
    virtual bool OpenSchematicEditor() = 0;

    /// Ask whether to delete \a aSymbol from \a aLibrary, as Altium's Confirm box asks, Yes and No
    virtual bool IsDeleteConfirmed( const wxString& aSymbol, const wxString& aLibrary ) = 0;
};

#endif // SCH_LIBRARY_PANEL_HOST_H
