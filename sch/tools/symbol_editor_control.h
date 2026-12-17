/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2019 CERN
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


#pragma once

#include <sch_base_frame.h>
#include <tools/sch_tool_base.h>

class SYMBOL_EDIT_FRAME;

/**
 * Handle actions for the various symbol editor and viewers.
 */
class SYMBOL_EDITOR_CONTROL : public wxEvtHandler, public SCH_TOOL_BASE<SCH_BASE_FRAME>
{
public:
    SYMBOL_EDITOR_CONTROL() :
            SCH_TOOL_BASE<SCH_BASE_FRAME>( "sch.SymbolLibraryControl" )
    {
    }

    /// @copydoc TOOL_INTERACTIVE::Init()
    bool Init() override;

    int AddLibrary( const TOOL_EVENT& aEvent );
    int AddSymbol( const TOOL_EVENT& aEvent );
    int EditSymbol( const TOOL_EVENT& aEvent );
    int EditLibrarySymbol( const TOOL_EVENT& aEvent );

    int Save( const TOOL_EVENT& aEvt );
    int Revert( const TOOL_EVENT& aEvent );

    /// Tools > Symbol Wizard (DIALOG_SYMBOL_WIZARD).
    int ShowSymbolWizard( const TOOL_EVENT& aEvent );

    /// Copy Component and Move Component (SYMBOL_EDIT_FRAME::CopySymbolToLibrary).
    int CopySymbolToLibrary( const TOOL_EVENT& aEvent );

    /// Tools > Model Manager (SYMBOL_EDIT_FRAME::ShowModelManager).
    int ShowModelManager( const TOOL_EVENT& aEvent );

    /// Tools > Document Options (SYMBOL_EDIT_FRAME::ShowLibraryOptions).
    int ShowLibraryOptions( const TOOL_EVENT& aEvent );

    int CutCopyDelete( const TOOL_EVENT& aEvent );
    int DuplicateSymbol( const TOOL_EVENT& aEvent );
    int RenameSymbol( const TOOL_EVENT& newName );
    int ExportSymbol( const TOOL_EVENT& aEvent );
    int ExportForOlderVersion( const TOOL_EVENT& aEvent );
    int ExportToAltium( const TOOL_EVENT& aEvent );
    int OpenDirectory( const TOOL_EVENT& aEvent );
    int OpenWithTextEditor( const TOOL_EVENT& aEvent );
    int ExportView( const TOOL_EVENT& aEvent );
    int ExportSymbolAsSVG( const TOOL_EVENT& aEvent );
    int AddSymbolToSchematic( const TOOL_EVENT& aEvent );

    int FlattenSymbol( const TOOL_EVENT& aEvent );

    int ShowElectricalTypes( const TOOL_EVENT& aEvent );
    int ShowPinNumbers( const TOOL_EVENT& aEvent );
    int ToggleProperties( const TOOL_EVENT& aEvent );
    int ToggleSyncedPinsMode( const TOOL_EVENT& aEvent );

    int ToggleHiddenPins( const TOOL_EVENT& aEvent );
    int ToggleHiddenFields( const TOOL_EVENT& aEvent );
    int TogglePinAltIcons( const TOOL_EVENT& aEvent );

    int ChangeUnit( const TOOL_EVENT& aEvent );

    /// Altium's New Part and Remove Part (#303)
    int NewUnit( const TOOL_EVENT& aEvent );
    int RemoveUnit( const TOOL_EVENT& aEvent );

    /// Tools > Mode > Next Mode (#303): the symbol shown in its next body style, after the last the first
    int CycleBodyStyle( const TOOL_EVENT& aEvent );

    /// Tools > Mode ▸ (#303): Previous, a mode chosen from the list, Add, Remove and Rename.
    int PreviousBodyStyle( const TOOL_EVENT& aEvent );
    int SelectBodyStyle( const TOOL_EVENT& aEvent );
    int AddBodyStyle( const TOOL_EVENT& aEvent );
    int RemoveBodyStyle( const TOOL_EVENT& aEvent );
    int RenameBodyStyle( const TOOL_EVENT& aEvent );

    /// View > Panels > SCH Library (#303)
    int ToggleSchLibraryPanel( const TOOL_EVENT& aEvent );
    int ToggleSymbolModelsPanel( const TOOL_EVENT& aEvent );

    /// Altium's Update Schematics (#303)
    int UpdateSchematics( const TOOL_EVENT& aEvent );

    /// The zoom popup of the key sequences (Z), as in the schematic editor
    int KeySequence( const TOOL_EVENT& aEvent );

    int PreviousSymbol( const TOOL_EVENT& aEvent );
    int NextSymbol( const TOOL_EVENT& aEvent );

    int DdAddLibrary( const TOOL_EVENT& aEvent );

    int ShowLibraryTable( const TOOL_EVENT& aEvent );

    int NextTab( const TOOL_EVENT& aEvent );
    int PrevTab( const TOOL_EVENT& aEvent );
    int CloseTab( const TOOL_EVENT& aEvent );

    /// Diff the currently-open symbol library against another .kicad_sym file.
    int CompareLibraryWithFile( const TOOL_EVENT& aEvent );

private:
    /// Set up handlers for various events.
    void setTransitions() override;
};
