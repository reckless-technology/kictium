/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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

#ifndef BASE_EDIT_FRAME_H
#define BASE_EDIT_FRAME_H

#include <memory>
#include <optional>

#include <pcb_base_frame.h>
#include <libraries/library_table.h>
#include <wx/timer.h>

#include <widgets/pcb_heads_up_model.h>

class ACTION_MENU;
class APPEARANCE_CONTROLS;
class PCB_LAYER_TAB_BAR;
class PCB_HEADS_UP;
class LIVE_HIGHLIGHT;
class PCB_DRC_RUN_BOX;
class DRC_VIOLATION_INDEX;
class DRC_VIOLATION_OVERLAY;
class LAYER_PAIR_SETTINGS;
class BOARD_ITEM_CONTAINER;
class PANEL_SELECTION_FILTER;
class PCB_TEXTBOX;
class PCB_TABLE;
class PCB_TEXT;
class PCB_SHAPE;
class FILEDLG_HOOK_NEW_LIBRARY;
struct PCB_SELECTION_FILTER_OPTIONS;
class PCB_BARCODE;
class PCB_GRID_ITEM;
class PCB_VERTEX_EDITOR_PANE;

/**
 * Common, abstract interface for edit frames.
 */
class PCB_BASE_EDIT_FRAME : public PCB_BASE_FRAME
{
public:
    PCB_BASE_EDIT_FRAME( KIWAY* aKiway, wxWindow* aParent, FRAME_T aFrameType,
                         const wxString& aTitle, const wxPoint& aPos, const wxSize& aSize,
                         long aStyle, const wxString& aFrameName );

    virtual ~PCB_BASE_EDIT_FRAME();

    bool TryBefore( wxEvent& aEvent ) override;

    /**
     * Open the layer-preset switcher (or the viewport switcher) once the event being handled has returned, and apply
     * what it selects. The switcher is not opened inside the caller: a modal loop run inside a key hook leaves the
     * key's message queued on Windows, where it is delivered again after the dialog closes. Callable from a key
     * handler and from a menu command alike.
     *
     * @param aIsViewport is true for the viewport switcher, false for the layer-preset switcher.
     * @param aStepKey is the key that advances the selection while the modifier is held.
     * @return true when the switcher is scheduled, false when it cannot open (no Appearance panel, the frame is not
     *         active, nothing to choose from) or is already open or scheduled.
     */
    bool OpenViewSwitcher( bool aIsViewport, int aStepKey );

    /// True when the frame has document or footprint tabs, which then own Ctrl+Tab and Ctrl+Shift+Tab (see
    /// DocumentTabsOwnTabKey()); the layer-preset and viewport switchers keep the keys only in a frame without tabs.
    virtual bool ownsDocumentTabKeys() const { return false; }

    /// True when the keyboard focus is in the Appearance panel or one of its children.
    bool isFocusInAppearancePanel() const;

    /**
     * Add View > Layer Preset Switcher, with Control+` as its key equivalent, on macOS only; elsewhere add nothing (#497).
     *
     * On macOS the canvas's tool dispatcher takes Control+` as a plain backquote before the frame's TryBefore sees it,
     * so the switcher never opened from the key. A menu key equivalent is matched first; its handler opens the switcher
     * through OpenViewSwitcher, with Control still held, as the key does on the other platforms.
     */
    void addLayerPresetSwitcherMenuItem( ACTION_MENU& aParent );

    /// View > Layer Preset Switcher (macOS): OpenViewSwitcher for the layer presets
    void onLayerPresetSwitcherMenu( wxCommandEvent& aEvent );

    /**
     * Add View > Next Tab and Previous Tab, with Control+Tab and Control+Shift+Tab as their key equivalents, on macOS
     * only; elsewhere add nothing (#493).
     *
     * Cocoa takes Control+Tab for its key-view loop before wxWidgets makes a key event of it, so the frames' char
     * hooks never see the Tab there. A menu key equivalent is matched first. On Linux and Windows the char hooks keep
     * the keys, and GTK refuses WXK_TAB as a menu accelerator anyway.
     */
    void addDocumentTabMenuItems( ACTION_MENU& aParent );

    /// Step the frame's document or footprint tabs, forward or back; a frame with tabs overrides it.
    virtual void stepDocumentTab( bool aForward ) { wxUnusedVar( aForward ); }

    /// View > Next Tab and Previous Tab (macOS)
    void onDocumentTabMenu( wxCommandEvent& aEvent );

    /// Redraw the Selection Filter pane's check boxes from the selection tool's filter after another view of the
    /// filter (the Properties panel's document rows) changed it.
    void RefreshSelectionFilterPanel();

    void doCloseWindow() override;

    /**
     * If a library name is given, creates a new footprint library in the project folder
     * with the given name. If no library name is given it prompts user for a library path,
     * then creates a new footprint library at that location.
     * If library exists, user is warned about that, and is given a chance
     * to abort the new creation, and in that case existing library is first deleted.
     *
     * @param aDialogTitle title for the file browser
     * @param aInitialPath is the initial path and filename shown in the file chooser dialog.
     * @return The newly created library path if library was successfully created, else
     *         wxEmptyString because user aborted or error.
     */
    wxString CreateNewLibrary( const wxString& aDialogTitle, const wxString& aInitialPath = wxEmptyString );

    wxString CreateNewProjectLibrary( const wxString& aDialogTitle, const wxString& aLibName );

    /**
     * Put up a dialog and allows the user to pick a library, for unspecified use.
     *
     * @param aDialogTitle title for the dialog window
     * @param aListLabel label for the list of libraries
     * @param aExtraCheckboxes list of label/valuePointer pairs from which to construct extra checkboxes
     *                         in the dialog.  Values are written back to the pointers when the dialog is
     *                         finished.
     * @return the library or wxEmptyString on abort.
     */
    wxString SelectLibrary( const wxString& aDialogTitle, const wxString& aListLabel,
                            const std::vector<std::pair<wxString, bool*>>& aExtraCheckboxes = {} );

    /**
     * Add an existing library to either the global or project library table.
     *
     * @param aDialogTitle is the dialog title.
     * @param aLibName the library to add; a file open dialog will be displayed if empty.
     * @param aScope
     * @return true if successfully added.
     */
    bool AddLibrary( const wxString& aDialogTitle, const wxString& aLibName = wxEmptyString,
                     std::optional<LIBRARY_TABLE_SCOPE> aScope = std::nullopt );

    /**
     * Install the corresponding dialog editor for the given item.
     *
     * @param aItem a pointer to the BOARD_ITEM to edit.
     */
    virtual void OnEditItemRequest( BOARD_ITEM* aItem [[maybe_unused]] ) {};

    /**
     * Create a new entry in undo list of commands.
     *
     * Add a picker to handle \a  aItemToCopy.
     *
     * @param aItemToCopy the board item modified by the command to undo.
     * @param aTypeCommand command type (see enum UNDO_REDO).
     */
    void SaveCopyInUndoList( EDA_ITEM* aItemToCopy, UNDO_REDO aTypeCommand ) override;

    /**
     * Create a new entry in undo list of commands.
     *
     * Add a list of pickers to handle a list of items.
     *
     * @param aItemsList the list of items modified by the command to undo.
     * @param aCommandType command type (see enum UNDO_REDO).
     */
    void SaveCopyInUndoList( const PICKED_ITEMS_LIST& aItemsList, UNDO_REDO aCommandType ) override;

    /**
     * As SaveCopyInUndoList, but appends the changes to the last undo item on the stack.
     */
    void AppendCopyToUndoList( const PICKED_ITEMS_LIST& aItemsList,
                               UNDO_REDO aCommandType ) override;

    /**
     * Redo the last edit:
     *  - Save the current board in Undo list
     *  - Get an old version of the board from Redo list
     */
    void RestoreCopyFromRedoList( wxCommandEvent& aEvent );

    /**
     * Undo the last edit:
     *  - Save the current board in Redo list
     *  - Get an old version of the board from Undo list
     */
    void RestoreCopyFromUndoList( wxCommandEvent& aEvent );

    /**
     * Perform an undo of the last edit **without** logging a corresponding redo.  Used to cancel
     * an in-progress operation.
     */
    void RollbackFromUndo();

    /**
     * Used in undo or redo command.
     *
     * Put data pointed by List in the previous state, i.e. the state memorized by \a aList.
     *
     * @param aList a PICKED_ITEMS_LIST pointer to the list of items to undo/redo.
     * @param aRehatchShapes is true to rehatch shapes on undo/redo.
     */
    void PutDataInPreviousState( PICKED_ITEMS_LIST* aList, bool aRehatchShapes = true );

    /**
     * Check if the undo and redo operations are currently blocked.
     */
    bool UndoRedoBlocked() const
    {
        return m_undoRedoBlocked;
    }

    /**
     * Enable/disable undo and redo operations.
     */
    void UndoRedoBlock( bool aBlock = true )
    {
        m_undoRedoBlocked = aBlock;
    }

    /**
     * Override this function in the PCB_BASE_EDIT_FRAME to refill the layer widget
     *
     * @param aVisible true if the grid must be shown.
     */
    void SetGridVisibility( bool aVisible ) override;

    void SetObjectVisible( GAL_LAYER_ID aLayer, bool aVisible = true );

    /**
     * Return the angle used for rotate operations.
     */
    virtual EDA_ANGLE GetRotationAngle() const;

    void ShowBarcodePropertiesDialog( PCB_BARCODE* aText );
    void ShowReferenceImagePropertiesDialog( BOARD_ITEM* aBitmap );
    void ShowTextPropertiesDialog( PCB_TEXT* aText );
    int ShowTextBoxPropertiesDialog( PCB_TEXTBOX* aTextBox );
    void ShowGraphicItemPropertiesDialog( PCB_SHAPE* aShape );
    void ShowGridItemPropertiesDialog( PCB_GRID_ITEM* aGridItem );

    void OpenVertexEditor( BOARD_ITEM* aItem );
    void CloseVertexEditor();
    void UpdateVertexEditorSelection( BOARD_ITEM* aItem );
    void OnVertexEditorPaneClosed( PCB_VERTEX_EDITOR_PANE* aPane );
    static wxString VertexEditorPaneName();

    wxAuiManager& GetAuiManager() { return m_auimgr; }

    void ActivateGalCanvas() override;

    virtual void SetBoard( BOARD* aBoard, PROGRESS_REPORTER* aReporter = nullptr ) override;

    COLOR_SETTINGS* GetColorSettings( bool aForceRefresh = false ) const override;

    /* full undo redo management : */

    // use EDA_BASE_FRAME::ClearUndoRedoList()
    // use EDA_BASE_FRAME::PushCommandToUndoList( PICKED_ITEMS_LIST* aItem )
    // use EDA_BASE_FRAME::PushCommandToRedoList( PICKED_ITEMS_LIST* aItem )

    /**
     * Free the undo or redo list from List element.
     *
     * Wrappers are deleted.  Data pointed by wrappers are deleted if not in use in schematic
     * i.e. when they are copy of a schematic item or they are no more in use (DELETED).
     * Items are removed from the beginning of the list so this function can be called to
     * remove old commands.
     *
     * @param whichList the #UNDO_REDO_CONTAINER to clear.
     * @param aItemCount the count of items to remove. \< 0 for all items.
     */
    void ClearUndoORRedoList( UNDO_REDO_LIST whichList, int aItemCount = -1 ) override;

    void ClearListAndDeleteItems( PICKED_ITEMS_LIST* aList );

    APPEARANCE_CONTROLS* GetAppearancePanel() { return m_appearancePanel; }

    /// Whether the AUI pane of the Appearance panel is shown
    bool IsAppearancePanelShown() { return m_auimgr.GetPane( AppearancePanelName() ).IsShown(); }

    /// The name of the AUI pane of the layer tab bar
    static wxString LayerTabBarPaneName() { return wxS( "LayerTabBar" ); }

    /**
     * Make the layer tab bar and dock it under the canvas, hidden. The Appearance panel must exist already. Call
     * ApplyLayerTabBarSetting() once the saved layout is restored.
     *
     * @param aDockLayer the AUI dock layer of the bottom dock the bar goes in.
     */
    void CreateLayerTabBar( int aDockLayer );

    /// Show or hide the bar as the stored setting says.
    void ApplyLayerTabBarSetting( bool aUpdate = true );

    /// True when the bar is showing now.
    bool IsLayerTabBarShown();

    /// Draw the bar again: the length of the names or the numbers on them changed.
    void RefreshLayerTabBar();

    /// The View menu item: store the opposite of what is showing, explicitly.
    void ToggleLayerTabBar();

    /// Make the heads-up display, a child window of the canvas, hidden. Call ApplyHeadsUpSetting() after it.
    void CreateHeadsUp();

    /// Altium's live net highlighting, or nullptr in an editor without it
    LIVE_HIGHLIGHT* GetLiveHighlight() const { return m_liveHighlight.get(); }

    /// Whether the hover box of Board Insight is showing now
    bool IsHoverShown() const;

    /// Show the hover box for the cursor where it is, now, whatever the delay and the pointer say. For tests.
    void ShowHoverNow();

    /// Take the hover box away and stop waiting to show it
    void HideHover();

    /// Start the wait for the cursor to rest, as long as the hover delay in the settings
    void StartHoverWait();

    /// Make the violation overlay and put it in the canvas. CreateHeadsUp() calls it.
    void CreateDrcOverlay();

    /// The violations shown on the board (nullptr before the canvas has made the overlay); the hover lines and the
    /// right-click Violations menu read it.
    const DRC_VIOLATION_INDEX* GetDrcViolationIndex() const;

    /**
     * Read the board's DRC markers again if they, the units or the colors changed, recolor the violating objects and
     * redraw the overlay. It costs one pass over the markers when nothing changed, and is called when the frame is idle.
     */
    void UpdateDrcOverlay();

    /// The box a long on-line design rule check shows over the canvas, null before the canvas has one
    PCB_DRC_RUN_BOX* GetDrcRunBox() { return m_drcRunBox.get(); }

    /// Show or hide the display as the stored setting says.
    void ApplyHeadsUpSetting();

    /// True when the display is showing now.
    bool IsHeadsUpShown() const;

    /// True when the display follows the cursor instead of sitting at the top left of the canvas.
    bool IsHeadsUpFollowing() const;

    /// The View menu item and its key: store the opposite of what is showing, explicitly.
    void ToggleHeadsUp();

    /// Follow the cursor or go back to the top left, and store which.
    void ToggleHeadsUpFollow();

    /// Say the display's present state again: the cursor, the active layer, the grid and the item under the cursor.
    /// It costs one comparison when nothing it shows has changed, and nothing at all while the display is hidden.
    void UpdateHeadsUp();

    /// Everything the heads-up display says for the cursor where it is, and the hover box with it
    HEADS_UP_STATE buildHeadsUpState();

    /// The highlighted net's length and node count are worked out again at the next update (the board changed).
    void InvalidateHeadsUpHighlight() { m_isHeadsUpHighlightValid = false; }

    /// The router's state for the display's routing line, or nothing when no route is being laid.
    void SetHeadsUpRoute( const std::optional<HEADS_UP_ROUTE>& aRoute );

    /// The move in progress for the display's move lines, or nothing when none is.
    void SetHeadsUpMove( const std::optional<HEADS_UP_MOVE>& aMove );

    /// The prompt and the distance of a measuring command for the display's measuring lines, or nothing.
    void SetHeadsUpMeasure( const std::optional<HEADS_UP_MEASURE>& aMeasure );

    /// How a moving part's net lines are shown (`N` while moving cycles it). It lasts for the session.
    NET_LINE_CONNECT_MODE GetNetLineConnectMode() const { return m_netLineConnectMode; }
    void                  SetNetLineConnectMode( NET_LINE_CONNECT_MODE aMode ) { m_netLineConnectMode = aMode; }

    /// Whether the tracks of a moving component follow it (`Shift+R` while moving). It lasts for the session.
    bool IsComponentRerouteOn() const { return m_isComponentRerouteOn; }
    void SetComponentRerouteOn( bool aIsOn ) { m_isComponentRerouteOn = aIsOn; }

    /// Whether a moving part's pick point aligns to the axes of other objects (Axes in the Ctrl+E snap panel).
    bool IsAxisAlignmentOn() const { return m_isAxisAlignmentOn; }
    void SetAxisAlignmentOn( bool aIsOn ) { m_isAxisAlignmentOn = aIsOn; }

    /// A move and the router's footprint drag pass the parts to one another through this (Shift+R while moving).
    void SetMoveHandOver( const std::optional<MOVE_HAND_OVER>& aHandOver ) { m_moveHandOver = aHandOver; }
    std::optional<MOVE_HAND_OVER> TakeMoveHandOver();

    /// The status bar's refresh, which every cursor move, layer change and tool event reaches; the display follows it.
    void UpdateStatusBar() override;

    /**
     * Access to the layer pair settings controller of the board, if available
     */
    LAYER_PAIR_SETTINGS* GetLayerPairSettings() { return m_layerPairSettings.get(); }

    void ToggleProperties() override;

    void GetContextualTextVars( BOARD_ITEM* aSourceItem, const wxString& aCrossRef,
                                wxArrayString* aTokens );

    void HighlightSelectionFilter( const PCB_SELECTION_FILTER_OPTIONS& aOptions );

    void ClearToolbarControl( int aId ) override;

protected:
    void configureToolbars() override;

    /**
     * Create a new library in the given table.  (The user will be consulted if the table is null.)
     */
    wxString createNewLibrary( const wxString& aDialogTitle, const wxString& aLibName,
                               const wxString& aInitialPath, std::optional<LIBRARY_TABLE_SCOPE> aScope = std::nullopt );

    void handleActivateEvent( wxActivateEvent& aEvent ) override;

    void saveCopyInUndoList( PICKED_ITEMS_LIST* commandToUndo, const PICKED_ITEMS_LIST& aItemsList,
                             UNDO_REDO aCommandType );

    void unitsChangeRefresh() override;

    const TOOL_ACTION* drawArcAction( ARC_DRAW_MODE aMode ) const override;

    void onDarkModeToggle( wxSysColourChangedEvent& aEvent );

protected:
    bool                    m_undoRedoBlocked;

    PANEL_SELECTION_FILTER*              m_selectionFilterPanel;
    APPEARANCE_CONTROLS*                 m_appearancePanel;
    PCB_LAYER_TAB_BAR*                   m_layerTabBar;
    std::unique_ptr<PCB_HEADS_UP>        m_headsUp;
    std::unique_ptr<LIVE_HIGHLIGHT>      m_liveHighlight; ///< Altium's live net highlighting (#222), board editor only
    std::unique_ptr<PCB_HEADS_UP>        m_hoverBox; ///< Board Insight's hover mode: a second display, at the cursor
    wxTimer                              m_hoverTimer;
    std::optional<wxPoint>               m_hoverRestPointer; ///< where the canvas last saw the pointer move, if it has
    bool                                   m_isHoverLearningPointer = true; ///< the next motion only learns the pointer
    std::unique_ptr<PCB_DRC_RUN_BOX>       m_drcRunBox;
    std::unique_ptr<DRC_VIOLATION_OVERLAY> m_drcOverlay;
    KIGFX::COLOR4D                         m_drcOverlayColor; ///< the DRC color the violators were last drawn in
    bool                                   m_isDrcOverlayColorSet = false;
    std::optional<HEADS_UP_ROUTE>        m_headsUpRoute;
    std::optional<HEADS_UP_MOVE>         m_headsUpMove;
    std::optional<HEADS_UP_MEASURE>        m_headsUpMeasure;
    NET_LINE_CONNECT_MODE                m_netLineConnectMode = NET_LINE_CONNECT_MODE::PAD_TO_PAD;
    bool                                   m_isComponentRerouteOn = false;
    bool                                   m_isAxisAlignmentOn = false;
    std::optional<MOVE_HAND_OVER>          m_moveHandOver;
    VECTOR2D                             m_headsUpLookupPosition;
    PCB_LAYER_ID                         m_headsUpLookupLayer;
    bool                                 m_isHeadsUpLookupValid;
    HEADS_UP_ITEM                        m_headsUpItem;
    std::optional<HEADS_UP_HIGHLIGHT>      m_headsUpHighlight;
    int                                    m_headsUpHighlightNetCode = -1;
    bool                                   m_isHeadsUpHighlightValid = false;
    std::unique_ptr<LAYER_PAIR_SETTINGS> m_layerPairSettings;

    PCB_VERTEX_EDITOR_PANE* m_vertexEditorPane;

    PCB_LAYER_BOX_SELECTOR* m_SelLayerBox; // a combo box to display and select active layer

    wxAuiNotebook*          m_tabbedPanel;        ///< Panel with Layers and Object Inspector tabs
};

#endif
