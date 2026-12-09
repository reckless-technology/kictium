/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.TXT for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include <wx/timer.h>

#include <math/vector2d.h>
#include <tool/tool_interactive.h>
#include <eda_item.h>
#include <selection_memory.h>

class COLLECTOR;
class KIID;
class wxWindow;


enum class SELECTION_MODE
{
    INSIDE_RECTANGLE,
    TOUCHING_RECTANGLE,
    INSIDE_LASSO,
    TOUCHING_LASSO
};


class SELECTION_TOOL : public TOOL_INTERACTIVE, public wxEvtHandler
{
public:
    SELECTION_TOOL( const std::string& aName );
    ~SELECTION_TOOL() {};

    /**
     * Update a menu's state based on the current selection.  The menu is passed in aEvent's
     * parameter.
     */
    int UpdateMenu( const TOOL_EVENT& aEvent );

    int  AddItemToSel( const TOOL_EVENT& aEvent );
    void AddItemToSel( EDA_ITEM* aItem, bool aQuietMode = false );
    int  AddItemsToSel( const TOOL_EVENT& aEvent );
    void AddItemsToSel( EDA_ITEMS* aList, bool aQuietMode = false );

    int  RemoveItemFromSel( const TOOL_EVENT& aEvent );
    void RemoveItemFromSel( EDA_ITEM* aItem, bool aQuietMode = false );
    int  RemoveItemsFromSel( const TOOL_EVENT& aEvent );
    void RemoveItemsFromSel( EDA_ITEMS* aList, bool aQuietMode = false );

    int ReselectItem( const TOOL_EVENT& aEvent );

    /**
     * A safer version of RemoveItemsFromSel( EDA_ITEMS ) which doesn't require the items to
     * still exist.
     */
    void RemoveItemsFromSel( std::vector<KIID>* aList, bool aQuietMode = false );

    void BrightenItem( EDA_ITEM* aItem );
    void UnbrightenItem( EDA_ITEM* aItem );

    /**
     * Show a popup menu to trim the COLLECTOR passed as aEvent's parameter down to a single
     * item.
     *
     * @note This routine **does not** modify the selection.
     */
    int SelectionMenu( const TOOL_EVENT& aEvent );

    SELECTION& GetSelection() { return selection(); }

    /**
     * Stop a long press menu that has been armed but not yet opened.
     *
     * For clicks another tool takes before the selection tool sees them, where its
     * own click handling never gets to stop the timer.
     */
    void StopDisambiguation() { m_disambiguateTimer.Stop(); }

    /// The selection memories of the document this tool works on (Altium's Ctrl+1 to Ctrl+8).
    SELECTION_MEMORY& GetMemory() { return m_memory; }

    /// Handles every selection memory action: store, add, recall, add to selection and apply.
    int SelectionMemoryCommand( const TOOL_EVENT& aEvent );

    /// Show the Selection Memory panel, or bring it to the front if it is open.
    int ShowSelectionMemoryPanel( const TOOL_EVENT& aEvent );

    /// Put the selection in a memory, or add it to what the memory holds.
    void StoreMemory( int aSlot, bool aIsAdding );

    /**
     * Take a memory's items that still exist and select them, zoom to them or mask the rest as the options say.
     *
     * @param aOptions is what to do with them.
     * @param aIsKeepingSelection is true to leave the current selection in place whatever the options say.
     * @return the number of items found.
     */
    int RecallMemory( int aSlot, const SELECTION_MEMORY::RECALL_OPTIONS& aOptions, bool aIsKeepingSelection = false );

    /// Empty a memory, if it is not locked.
    void ClearMemory( int aSlot );

    /// How many items of a memory still exist in the document.
    int CountMemoryItems( int aSlot );

    /// The text the panel shows for a memory.
    wxString MemoryStatusText( int aSlot );

    /// Stop dimming what a recall masked, or what Cross Probe dimmed.
    void ClearMemoryMask() { maskMemoryItems( nullptr ); }

    /**
     * Dim everything but these items, as a recall's Mask does, but dimmed to the Navigation setting rather than to the
     * Mask's fixed level. Does nothing where the editor cannot dim.
     *
     * @param aItems are the items left undimmed.
     * @param aKeepFraction is the share of its color or opacity that everything else keeps, 0 to 1.
     */
    virtual void DimAllBut( const EDA_ITEMS& aItems, double aKeepFraction )
    {
        (void) aItems;
        (void) aKeepFraction;
    }

    /// Forget every memory: the document changed or closed.
    void ResetMemory();

    virtual void EnterGroup() {}
    virtual void ExitGroup( bool aSelectGroup [[maybe_unused]] = false ) {}

protected:
    /**
     * Return a reference to the selection.
     */
    virtual SELECTION& selection() = 0;

    /**
     * The item with this identifier if it exists in the document the tool works on, anywhere in it. An editor that
     * has no selection memories finds nothing.
     */
    virtual EDA_ITEM* resolveMemoryItem( const KIID& aId )
    {
        (void) aId;
        return nullptr;
    }

    /**
     * The item with this identifier if it exists and can be selected now. The schematic editor sees one sheet at a
     * time, so an item of another sheet exists but cannot be selected.
     */
    virtual EDA_ITEM* resolveSelectableMemoryItem( const KIID& aId ) { return resolveMemoryItem( aId ); }

    /// Any pointer that differs from one document to the next: the memories belong to the document.
    virtual const void* memoryDocument() { return nullptr; }

    /**
     * Dim everything but these items (nullptr: stop dimming). Does nothing where the editor cannot.
     */
    virtual void maskMemoryItems( const EDA_ITEMS* aItems ) { (void) aItems; }

    /// Reset the memories if the document is not the one they were made in.
    void syncMemoryDocument();

    /// Register the selection memory actions; the editors' setTransitions() call it.
    void setSelectionMemoryTransitions();

    /**
     * Start the process to show our disambiguation menu once the user has kept the mouse down
     * for the minimum time.
     * @param aEvent
     */
    void onDisambiguationExpire( wxTimerEvent& aEvent );

    /**
     * Take necessary action mark an item as selected.
     */
    virtual void select( EDA_ITEM* aItem ) = 0;

    /**
     * Take necessary action mark an item as unselected.
     */
    virtual void unselect( EDA_ITEM* aItem ) = 0;

    /**
     * Highlight the item visually.
     *
     * @param aItem is the item to highlight.
     * @param aHighlightMode should be either SELECTED or BRIGHTENED
     * @param aGroup is the group to add the item to in the BRIGHTENED mode.
     */
    virtual void highlight( EDA_ITEM* aItem, int aHighlightMode, SELECTION* aGroup = nullptr ) = 0;

    /**
     * Unhighlight the item visually.
     *
     * @param aItem is the item to highlight.
     * @param aHighlightMode should be either SELECTED or BRIGHTENED
     * @param aGroup is the group to remove the item from.
     */
    virtual void unhighlight( EDA_ITEM* aItem, int aHighlightMode, SELECTION* aGroup = nullptr ) = 0;

    /**
     * Set the configuration of m_additive, m_subtractive, m_exclusive_or, m_skip_heuristics
     * from the state of modifier keys SHIFT, CTRL, ALT and depending on the OS
     */
    void setModifiersState( bool aShiftState, bool aCtrlState, bool aAltState );

    /**
     * True if a selection modifier is enabled, false otherwise.
     */
    bool hasModifier();

    /**
     * Determine if ctrl-click is highlight net or XOR selection.
     */
    virtual bool ctrlClickHighlights() { return false; }

    /**
     * Whether Ctrl+drag gives the other of the editor's move and drag commands. Then Ctrl no longer adds to a box
     * selection. Only the schematic editor.
     */
    virtual bool ctrlDragMayInvertDragAction() { return false; }

public:
    /**
     * Pure decision on whether Shift+Ctrl+click adds the net to the highlighted ones. Only in the Altium-style profile,
     * with Ctrl+click highlighting: stock KiCad keeps the subtractive selection it has always had there.
     */
    static bool IsHighlightAddModifier( bool aCtrlState, bool aShiftState, bool aIsCtrlClickHighlight,
                                        bool aIsAltiumProfile );

protected:
    bool doSelectionMenu( COLLECTOR* aCollector );

protected:
    bool m_additive;         ///< Items should be added to sel (instead of replacing).
    bool m_subtractive;      ///< Items should be removed from selection.
    bool m_exclusive_or;     ///< Items' selection state should be toggled.
    bool m_inSelectMultiple; ///< A selection box is being dragged out.

    /// Show disambiguation menu for all items under the cursor rather than trying to narrow
    /// them down first using heuristics.
    bool m_skip_heuristics;
    bool m_highlight_modifier;     ///< Select highlight net on left click.
    bool m_highlight_add_modifier; ///< Add the net to the highlighted ones on left click.
    bool m_drag_additive;          ///< Add multiple items to selection.
    bool m_drag_subtractive;       ///< Remove multiple from selection.

    bool m_canceledMenu; ///< Sets to true if the disambiguation menu was canceled.

    wxTimer m_disambiguateTimer; ///< Timer to show the disambiguate menu.

    VECTOR2I m_originalCursor; ///< Location of original cursor when starting click.

    SELECTION_MEMORY m_memory;                ///< The eight selection memories.
    wxWindow*        m_memoryPanel = nullptr; ///< The Selection Memory panel while it is open.
};
