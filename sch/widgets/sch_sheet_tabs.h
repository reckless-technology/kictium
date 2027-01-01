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

#ifndef SCH_SHEET_TABS_H
#define SCH_SHEET_TABS_H

#include <functional>
#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

class EDITOR_TABS_PANEL;
class EDA_DRAW_PANEL_GAL;
class SCH_SHEET_PATH;
class wxWindow;


/**
 * One sheet of the hierarchy as the tabs see it: which sheet (the key is the sheet path's text), what to call it, and
 * where it is in the hierarchy.
 */
struct SCH_SHEET_TAB_SHEET
{
    wxString key;      ///< The sheet path, as text: unique for each sheet in the hierarchy
    wxString name;     ///< The sheet's name, or the name of its file when it has none
    wxString fullPath; ///< The human readable path, which tells apart two sheets of the same name
};


/**
 * @return the sheet at aPath as the tabs see it.
 */
SCH_SHEET_TAB_SHEET SchSheetTabEntry( const SCH_SHEET_PATH& aPath );


/**
 * The sheets open as tabs in the schematic editor, without a window: the model the strip is made to match.
 *
 * It holds sheets by their path and nothing else. The schematic stays what it is, and the frame's current sheet, so
 * opening a tab, raising it and closing it never touch a sheet's data. The root sheet is always the first tab and
 * cannot be closed.
 */
class SCH_SHEET_TAB_SET
{
public:
    /// The tabs start with the root sheet alone, active.
    explicit SCH_SHEET_TAB_SET( const SCH_SHEET_TAB_SHEET& aRoot );

    /**
     * Open the tab of a sheet, or raise it when it is open, and make it the active one.
     *
     * @return true when a tab was added.
     */
    bool Show( const SCH_SHEET_TAB_SHEET& aSheet );

    /**
     * Close a tab.
     *
     * @param aSuccessor Receives the key of the tab that becomes active when the closed tab was the active one, the
     *                   one that takes its place in the strip (its right neighbor, or the last tab).
     * @return false for the root sheet and for a key that is not open, leaving everything as it was.
     */
    bool Close( const wxString& aKey, wxString* aSuccessor = nullptr );

    /**
     * Bring the tabs in line with the hierarchy as it is now: a tab whose sheet is gone is dropped, a sheet that was
     * renamed or moved is named afresh, and the root tab follows the root sheet when a different schematic was loaded.
     * The active tab goes to the root when its own sheet is gone. The first sheet of the hierarchy is the root.
     *
     * @return true when anything changed.
     */
    bool Reconcile( const std::vector<SCH_SHEET_TAB_SHEET>& aHierarchy );

    struct TAB
    {
        wxString key;
        wxString name;
        wxString fullPath;
    };

    const std::vector<TAB>& Tabs() const { return m_tabs; }

    /// The index of the tab with this key, or -1.
    int Find( const wxString& aKey ) const;

    const wxString& ActiveKey() const { return m_activeKey; }

    /// What the tab at an index says: the sheet's name, or its whole path when another open tab has the same name.
    wxString Title( int aIndex ) const;

    /// Every tab's title, in order.
    std::vector<wxString> Titles() const;

private:
    std::vector<TAB> m_tabs;
    wxString         m_activeKey;
};


/**
 * The schematic editor's strip of sheet tabs over its one canvas: the model above shown on upstream's tabs panel.
 *
 * The frame owns the panel (the center pane, holding the canvas) and tells this class what changed; this class tells
 * the frame which sheet a click or a close needs. Nothing here knows the schematic.
 */
class SCH_SHEET_TABS
{
public:
    /**
     * @param aPanel The strip over the canvas, with its callbacks to be set by this constructor.
     * @param aRoot  The root sheet, whose tab is made at once.
     */
    SCH_SHEET_TABS( EDITOR_TABS_PANEL* aPanel, const SCH_SHEET_TAB_SHEET& aRoot );
    ~SCH_SHEET_TABS();

    /// Go to a sheet: the frame shows it, given its key. Set by the frame.
    std::function<void( const wxString& )> onNavigate;

    /// Whether the sheet with this key has edits not saved. Set by the frame.
    std::function<bool( const wxString& )> isModified;

    /// The key of the sheet the frame shows now. Set by the frame.
    std::function<wxString()> currentKey;

    /**
     * The root sheet's tab was closed. The root sheet is the document, so closing its tab closes the schematic: the
     * frame asks to save what is modified and then closes, and the tab stays until it does. Set by the frame.
     */
    std::function<void()> onCloseDocument;

    /// The sheet just shown: open or raise its tab.
    void ShowSheet( const SCH_SHEET_TAB_SHEET& aSheet );

    /// The hierarchy changed (a sheet added, deleted or renamed, another schematic loaded).
    void Reconcile( const std::vector<SCH_SHEET_TAB_SHEET>& aHierarchy );

    /// Redraw the modified marks.
    void RefreshMarks();

    const SCH_SHEET_TAB_SET& Model() const { return m_set; }

private:
    /// Make the strip's tabs the model's, in order, with the model's titles.
    void syncStrip();

    EDITOR_TABS_PANEL* m_panel;
    SCH_SHEET_TAB_SET  m_set;
    bool               m_syncing = false; ///< The strip is being made to match the model
    bool               m_closing = false; ///< A tab is being closed, and the strip removes it itself
};

#endif // SCH_SHEET_TABS_H
