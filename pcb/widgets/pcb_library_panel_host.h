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

#ifndef PCB_LIBRARY_PANEL_HOST_H
#define PCB_LIBRARY_PANEL_HOST_H

#include <memory>
#include <vector>

#include <wx/string.h>

#include <lib_id.h>
#include <libraries/library_revision.h>

class BOARD_ITEM;
class EDA_ITEM;
class FOOTPRINT;
class FOOTPRINT_PREVIEW_WIDGET;
class KIID;
class TOOL_ACTION;
class wxWindow;

/**
 * What the PCB Library panel needs of the footprint editor, and no more (#893): the footprints of a library, the
 * footprint being edited, and the editor's commands. The footprint editor answers it for the panel it shows; a test
 * answers it with libraries of its own.
 */
class PCB_LIBRARY_PANEL_HOST
{
public:
    virtual ~PCB_LIBRARY_PANEL_HOST() = default;

    /// The footprints of the library \a aNickname, as the library holds them; none when it cannot be read.
    virtual std::vector<const FOOTPRINT*> LibraryFootprints( const wxString& aNickname ) const = 0;

    /// The library's revision (#864), which changes whenever what #LibraryFootprints gives for it changes, wherever
    /// the change was made. Compared only for equality
    virtual LIBRARY_REVISION LibraryRevision( const wxString& aNickname ) const = 0;

    /// A copy of the footprint \a aName of the library \a aNickname, as it was last saved; null when it cannot be read.
    virtual std::unique_ptr<FOOTPRINT> LoadLibraryFootprint( const wxString& aNickname,
                                                             const wxString& aName ) const = 0;

    /// The footprint the editor has open, with its edits not yet saved; null for none.
    virtual const FOOTPRINT* EditedFootprint() const = 0;

    /// Where the footprint the editor has open came from.
    virtual LIB_ID EditedFootprintId() const = 0;

    /// The library, and the footprint if any, the editor is working on: the library tree's choice or the open one.
    virtual LIB_ID TargetFootprintId() const = 0;

    /// The item \a aUuid of the footprint the editor has open; null when it has none.
    virtual BOARD_ITEM* ResolveEditedItem( const KIID& aUuid ) const = 0;

    /// \a aValue, a length in internal units, as the editor shows lengths, with its units.
    virtual wxString LengthText( int aValue ) const = 0;

    /// A preview of library footprints, made in \a aParent; null where the host has none to give.
    virtual FOOTPRINT_PREVIEW_WIDGET* CreatePreview( wxWindow* aParent ) = 0;

    /// True when a board editor is open to take a footprint (Place).
    virtual bool IsBoardEditorOpen() const = 0;

    /// Open \a aId in the editor.
    virtual void LoadFootprint( const LIB_ID& aId ) = 0;

    /// Choose \a aId in the library tree; a footprint name left empty chooses the library.
    virtual void SelectInLibraryTree( const LIB_ID& aId ) = 0;

    /// Run the editor's \a aAction.
    virtual void RunAction( const TOOL_ACTION& aAction ) = 0;

    /// Run the editor's \a aAction on \a aItem.
    virtual void RunActionOnItem( const TOOL_ACTION& aAction, EDA_ITEM* aItem ) = 0;

    /// Ask the user, then delete \a aId from its library. False when they decline or it could not be deleted.
    virtual bool DeleteFromLibrary( const LIB_ID& aId ) = 0;

    /// Close the editor's tab of \a aId, when it has one.
    virtual void CloseFootprintTab( const LIB_ID& aId ) = 0;

    /// Read the libraries into the library tree again.
    virtual void SyncLibraryTree() = 0;
};

#endif // PCB_LIBRARY_PANEL_HOST_H
