/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2009 Jean-Pierre Charras, jaen-pierre.charras@gipsa-lab.inpg.com
 * Copyright (C) 2011 Wayne Stambaugh <stambaughw@gmail.com>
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

#ifndef DRAW_FRAME_H_
#define DRAW_FRAME_H_

#include <api/plugin_action_scope.h>
#include <eda_base_frame.h>
#include <kiway_player.h>
#include <gal/gal_display_options.h>
#include <gal_display_options_common.h>
#include <gal/color4d.h>
#include <class_draw_panel_gal.h>
#include <kiid.h>
#include <hotkeys_basic.h>
#include <lib_id.h>
#include <tool/arc_draw_mode.h>

#include <functional>
#include <set>
#include <wx/weakref.h>
#include <vector>

struct EDA_SEARCH_DATA;
struct FOCUS_FACTS;
struct FRAME_FACTS;
struct KEY_PRESS;
struct KEY_ROUTE;
struct PLUGIN_ACTION;
class LIB_TREE;
class EDA_ITEM;
class ACTION_TOOLBAR;
class GRID_HELPER;
class COLOR_SETTINGS;
class LOCKFILE;
class TOOL_MENU;
class APP_SETTINGS_BASE;
class wxFindReplaceData;
class SEARCH_PANE;
class HOTKEY_CYCLE_POPUP;
class PROPERTIES_PANEL;
class NET_INSPECTOR_PANEL;
class GIT_COMMIT_PANE;
enum class BITMAP_TYPE;
class FILEDLG_HOOK_NEW_LIBRARY;

namespace KIGFX
{
class GAL_DISPLAY_OPTIONS;
class RENDER_SETTINGS;
} // namespace KIGFX

using KIGFX::COLOR4D;
using KIGFX::RENDER_SETTINGS;

#define LIB_EDIT_FRAME_NAME wxT( "LibeditFrame" )
#define LIB_VIEW_FRAME_NAME wxT( "ViewlibFrame" )
#define SCH_EDIT_FRAME_NAME wxT( "SchematicFrame" )
#define SYMBOL_CHOOSER_FRAME_NAME wxT( "SymbolChooserFrame" )
#define PL_EDITOR_FRAME_NAME wxT( "PlEditorFrame" )
#define FOOTPRINT_WIZARD_FRAME_NAME wxT( "FootprintWizard" )
#define FOOTPRINT_CHOOSER_FRAME_NAME wxT( "FootprintChooserFrame" )
#define FOOTPRINT_EDIT_FRAME_NAME wxT( "ModEditFrame" )
#define FOOTPRINT_VIEWER_FRAME_NAME wxT( "ModViewFrame" )
#define PCB_EDIT_FRAME_NAME wxT( "PcbFrame" )


/**
 * The base class for create windows for drawing purpose.
 *
 * The Eeschema, Pcbnew and GerbView main windows are just a few examples of classes
 * derived from EDA_DRAW_FRAME.
 */
class EDA_DRAW_FRAME : public KIWAY_PLAYER
{
public:
    EDA_DRAW_FRAME( KIWAY* aKiway, wxWindow* aParent, FRAME_T aFrameType, const wxString& aTitle, const wxPoint& aPos,
                    const wxSize& aSize, long aStyle, const wxString& aFrameName, const EDA_IU_SCALE& aIuScale );

    ~EDA_DRAW_FRAME();

    /**
     * Mark a schematic file as being in use.
     *
     * Use #ReleaseFile() to undo this.
     *
     * @param aFileName full path to the file.
     * @return true if the file is locked or read-only, false otherwise.
     */
    bool LockFile( const wxString& aFileName );

    /**
     * Release the current file marked in use.  See m_file_checker.
     */
    void ReleaseFile();

    EDA_SEARCH_DATA& GetFindReplaceData();
    wxArrayString&   GetFindHistoryList() { return m_findStringHistoryList; }
    wxArrayString&   GetReplaceHistoryList() { return m_replaceStringHistoryList; }

    virtual void             SetPageSettings( const PAGE_INFO& aPageSettings ) = 0;
    virtual const PAGE_INFO& GetPageSettings() const = 0;

    /**
     * Works off of GetPageSettings() to return the size of the paper page in
     * the internal units of this particular view.
     */
    virtual const VECTOR2I GetPageSizeIU() const = 0;

    /**
     * For those frames that support polar coordinates.
     */
    bool GetShowPolarCoords() const { return m_polarCoords; }
    void SetShowPolarCoords( bool aShow ) { m_polarCoords = aShow; }

    void ToggleUserUnits() override;

    /**
     * Get the pair or units in current use.
     *
     * The primary unit is the main unit of the frame, and the secondary unit is the unit
     * of the other system that was used most recently.
     */
    void GetUnitPair( EDA_UNITS& aPrimaryUnit, EDA_UNITS& aSecondaryUnits ) override;

    /**
     * Return the absolute coordinates of the origin of the snap grid.
     *
     * This is treated as a relative offset and snapping will occur at multiples of the grid
     * size relative to this point.
     */
    virtual const VECTOR2I& GetGridOrigin() const = 0;
    virtual void            SetGridOrigin( const VECTOR2I& aPosition ) = 0;

    virtual std::unique_ptr<GRID_HELPER> MakeGridHelper();

    /**
     * Return the nearest \a aGridSize location to \a aPosition.
     *
     * @param aPosition The position to check.
     * @return The nearest grid position.
     */
    VECTOR2I GetNearestGridPosition( const VECTOR2I& aPosition ) const;

    /**
     * Return the nearest \a aGridSize / 2 location to \a aPosition.
     *
     * This is useful when attempting for keep outer points on grid but
     * not the middle point.
     *
     * @param aPosition The position to check.
     * @return The nearest half-grid position.
     */
    VECTOR2I GetNearestHalfGridPosition( const VECTOR2I& aPosition ) const;

    virtual const TITLE_BLOCK& GetTitleBlock() const = 0;
    virtual void               SetTitleBlock( const TITLE_BLOCK& aTitleBlock ) = 0;

    // the background color of the draw canvas:
    // Virtual because some frames can have a specific way to get/set the bg color
    virtual COLOR4D GetDrawBgColor() const { return m_drawBgColor; }
    virtual void    SetDrawBgColor( const COLOR4D& aColor ) { m_drawBgColor = aColor; }

    /// Returns a pointer to the active color theme settings
    virtual COLOR_SETTINGS* GetColorSettings( bool aForceRefresh = false ) const;

    /**
     * @param aTitle dialog title
     * @param doOpen if true runs an Open Library browser, otherwise New Library
     * @param aFilename for New may contain a default name; in both cases return the chosen
     *                  filename.
     * @param wildcard a wildcard to filter the displayed files
     * @param ext the library file extension
     * @param isDirectory indicates the library files are directories
     * @param aFileDlgHook optional; adds customized controls to dialog
     * @return true for OK; false for Cancel.
     */
    bool LibraryFileBrowser( const wxString& aTitle, bool doOpen, wxFileName& aFilename, const wxString& wildcard,
                             const wxString& ext, bool isDirectory, FILEDLG_HOOK_NEW_LIBRARY* aFileDlgHook = nullptr );

    void CommonSettingsChanged( int aFlags ) override;

    /**
     * Apply the Altium-style mouse preset once, and say so in the info bar when it changed an existing
     * configuration's settings. The preset is recorded as applied in a stored setting, so it is never applied again and never overrides
     * what the user changes later (Altium-style note, #mouse).
     */
    void ApplyMousePresetOnce();

    /**
     * Make the Altium-style color theme (Kictium Transparent 2D) this editor's theme once. It is recorded as applied in the editor's stored settings, so it is never applied again and never
     * overrides a theme the user picks later (Altium-style note, #pcb-views).
     *
     * @param aReloadColors reload the colors of this frame at once; false where a settings reload is about to follow.
     * @return true when the theme was set by this call.
     */
    bool ApplyColorThemeOnce( bool aReloadColors = true );

    virtual wxString GetScreenDesc() const;
    virtual wxString GetFullScreenDesc() const;

    /**
     * Return a pointer to a BASE_SCREEN or one of its derivatives.
     *
     * It is overloaded by derived classes to return #SCH_SCREEN or #PCB_SCREEN.
     */
    virtual BASE_SCREEN* GetScreen() const { return m_currentScreen; }

    void EraseMsgBox();

    // Toolbar-related functions
    virtual void ReCreateHToolbar() {};
    virtual void ReCreateVToolbar() {};
    virtual void ReCreateLeftToolbar() {};
    virtual void ReCreateAuxiliaryToolbar() {}

    /*
     * These 4 functions provide a basic way to show/hide grid and /get/set grid color.
     *
     * These parameters are saved in KiCad config for each main frame.
     */
    bool         IsGridVisible();
    virtual void SetGridVisibility( bool aVisible );

    bool         IsGridOverridden();
    virtual void SetGridOverrides( bool aOverride );

    virtual COLOR4D GetGridColor() { return m_gridColor; }
    virtual void    SetGridColor( const COLOR4D& aColor ) { m_gridColor = aColor; }

    /**
     * Command event handler for selecting grid sizes.
     *
     * All commands that set the grid size should eventually end up here. This is where the
     * application setting is saved.  If you override this method, make sure you call down
     * to the base class.
     *
     * @param event Command event from the grid size combobox on the toolbar.
     */
    void OnSelectGrid( wxCommandEvent& event );

    /**
     * Rebuild the grid combobox to respond to any changes in the GUI (units, user
     * grid changes, etc.).
     */
    void UpdateGridSelectBox();

    /**
     * Update the checked item in the grid wxchoice.
     */
    void OnUpdateSelectGrid( wxUpdateUIEvent& aEvent );

    /**
     * Update the checked item in the zoom wxchoice.
     */
    void OnUpdateSelectZoom( wxUpdateUIEvent& aEvent );

    /**
     * Show the current zoom in the zoom wxchoice, as a preset or as its own entry.
     */
    void SyncZoomSelectBox();

    /**
     * Rebuild the grid combobox to respond to any changes in the GUI (units, user
     * grid changes, etc.)
     */
    void UpdateZoomSelectBox();

    /**
     * Return a human readable value for display in dialogs.
     */
    const wxString GetZoomLevelIndicator() const;

    /**
     * Set the zoom factor when selected by the zoom list box in the main tool bar.
     *
     * @note List position 0 is fit to page.
     *       List position >= 1 = zoom (1 to zoom max).
     *       Last list position is custom zoom not in zoom list.
     */
    virtual void OnSelectZoom( wxCommandEvent& event );

    /**
     * Recalculate the size of toolbars and display panel when the frame size changes.
     */
    virtual void OnSize( wxSizeEvent& event ) override;

    void OnMove( wxMoveEvent& aEvent ) override;

    /**
     * Rebuild the GAL and redraws the screen.  Call when something went wrong.
     */
    virtual void HardRedraw();

    /**
     * Redraw the screen with best zoom level and the best centering that shows all the
     * page or the board.
     */
    virtual void Zoom_Automatique( bool aWarpPointer );

    /**
     * Useful to focus on a particular location, in find functions.
     *
     * Move the graphic cursor (crosshair cursor) at a given coordinate and reframes the
     * drawing if the requested point is out of view or if center on location is requested.
     *
     * @param aPos is the point to go to.
     * @param aAllowScroll is the flag to enable location scrolling.
     */
    void FocusOnLocation( const VECTOR2I& aPos, bool aAllowScroll = true );

    /**
     * Zoom to a box for navigation (Cross Probe): the box is made at least 2 mm across and the view is as much larger
     * than it as the Highlight Methods zoom level says, see ZoomInflationForLevel().
     *
     * @param aBox is the box to show.
     * @param aLevel is the zoom level, 0 (far) to 100 (close).
     */
    void ZoomToNavigationBox( const BOX2I& aBox, int aLevel );

    /// Center the view on a point and leave the zoom as it is (Cross Select Mode's Reposition).
    void CenterViewOn( const VECTOR2I& aPos );

    /**
     * Focus on a particular canvas item.
     *
     * @param aItem is the item to focus on. nullptr clears the focus.
     * @param aAllowScroll is the flag to enable item scrolling.
     */
    virtual void FocusOnItem( EDA_ITEM* aItem [[maybe_unused]], bool aAllowScroll [[maybe_unused]] = true ) {}

    virtual void ClearFocus() { FocusOnItem( nullptr ); }

    /**
     * Construct a "basic" menu for a tool, containing only items that apply to all tools
     * (e.g. zoom and grid).
     */
    void AddStandardSubMenus( TOOL_MENU& aMenu );

    /**
     * Print the drawing-sheet (frame and title block).
     *
     * @param aSettings are the rendering settings used for printing.
     * @param aScreen screen to draw.
     * @param aProperties Optional properties for text variable resolution.
     * @param aMils2Iu The mils to Iu conversion factor.
     * @param aFilename The filename to display in basic inscriptions.
     * @param aSheetLayer The layer displayed from PcbNew.
     */
    void PrintDrawingSheet( const RENDER_SETTINGS* aSettings, BASE_SCREEN* aScreen,
                            const std::map<wxString, wxString>* aProperties, double aMils2Iu, const wxString& aFilename,
                            const wxString& aSheetLayer = wxEmptyString );

    void DisplayToolMsg( const wxString& msg ) override;

    void DisplayConstraintsMsg( const wxString& msg );

    /**
     * Called when modifying the page settings.
     *
     * In derived classes it can be used to modify parameters like draw area size,
     * and any other local parameter related to the page settings.
     */
    virtual void OnPageSettingsChange() {}

    /** Create the status line (like a wxStatusBar). This is actually a KISTATUSBAR status bar.
     * the specified number of fields is the extra number of fields, not the full field count.
     * @return a KISTATUSBAR (derived from wxStatusBar)
     */
    wxStatusBar* OnCreateStatusBar( int number, long style, wxWindowID id, const wxString& name ) override;

    /**
     * Update the status bar information.
     *
     * The EDA_DRAW_FRAME level updates the absolute and relative coordinates and the
     * zoom information.  If you override this virtual method, make sure to call this
     * subclassed method.
     */
    void UpdateStatusBar() override;

    /**
     * Display current unit pane in the status bar.
     */
    void DisplayUnitsMsg();

    /**
     * Display current grid size in the status bar.
     */
    virtual void DisplayGridMsg();

    bool GetOverrideLocks() const;

    void LoadSettings( APP_SETTINGS_BASE* aCfg ) override;
    void SaveSettings( APP_SETTINGS_BASE* aCfg ) override;

    /**
     * Append a message to the message panel.
     *
     * This helper method checks to make sure the message panel exists in the frame and
     * appends a message to it using the message panel AppendMessage() method.
     *
     * @param aTextUpper The message upper text.
     * @param aTextLower The message lower text.
     * @param aPadding Number of spaces to pad between messages.
     */
    void AppendMsgPanel( const wxString& aTextUpper, const wxString& aTextLower, int aPadding = 6 );

    /**
     * Clear all messages from the message panel.
     */
    virtual void ClearMsgPanel();

    /**
     * Clear the message panel and populates it with the contents of \a aList.
     *
     * @param aList is the list of #MSG_PANEL_ITEM objects to fill the message panel.
     */
    void SetMsgPanel( const std::vector<MSG_PANEL_ITEM>& aList );
    void SetMsgPanel( EDA_ITEM* aItem );

    /**
     * Helper function that erases the msg panel and then appends a single message
     *
     * @param aTextUpper The message upper text.
     * @param aTextLower The message lower text.
     * @param aPadding Number of spaces to pad between messages.
     */
    void SetMsgPanel( const wxString& aTextUpper, const wxString& aTextLower, int aPadding = 6 );

    /**
     * Redraw the message panel.
     */
    virtual void UpdateMsgPanel();

    virtual LIB_TREE* GetLibTree() const { return nullptr; }
    virtual LIB_ID    GetTargetLibId() const { return LIB_ID(); }

    virtual bool IsLibraryTreeShown() const { return false; }
    virtual void ToggleLibraryTree() {};
    virtual void FocusLibraryTreeInput() {};

    PROPERTIES_PANEL* GetPropertiesPanel() { return m_propertiesPanel; }

    virtual void UpdateProperties();

    virtual void ToggleProperties() {}

    /**
     * Show or hide the selection filter pane, on its own. The editors without one do nothing.
     * The Altium-style profile binds it to F12 (Altium-style note, #panels-and-toolbars).
     */
    virtual void ToggleSelectionFilter();

    /**
     * Hide every panel the frame shows, or show again the ones the last hide put away. The toolbars, the canvas and
     * the message panel stay. A panel opened since the hide is left as it is.
     */
    void ToggleAllPanes();

    /**
     * Move the keyboard focus from the canvas to the panel last used (the Properties panel the first time), or from
     * a panel back to the canvas.
     */
    void SwitchPanelFocus();

    /**
     * The Ctrl chord a key stands for when the menu loop receives it with only the menu bar active, as on Windows after
     * one Esc closes a menu the mouse opened: the loop would end and swallow the key (#480).
     *
     * @param aMenuChar is the character the menu loop received: 1 to 26 for Ctrl+A to Ctrl+Z.
     * @param aIsPopupOpen is true while a menu is dropped down, whose keys stay with it.
     * @param aIsControlDown is true while Ctrl is held.
     * @param aIsAltDown is true while Alt is held, as for a mnemonic or AltGr.
     * @return the chord's letter, 'A' to 'Z', or 0 when the key belongs to the menu.
     */
    static int MenuBarChordKey( int aMenuChar, bool aIsPopupOpen, bool aIsControlDown, bool aIsAltDown );

    /// The key press of Ctrl+\a aKey, for a chord the menu loop took (#MenuBarChordKey)
    static wxKeyEvent MenuBarChordEvent( int aKey, bool aIsShiftDown );

    /**
     * Whether a pane is one of the panels #ToggleAllPanes hides and #SwitchPanelFocus visits: not a toolbar, the
     * canvas or the message panel, and with a window.
     */
    static bool IsPanelPane( const wxAuiPaneInfo& aPane );

    /**
     * The panel #SwitchPanelFocus goes to: \a aLastUsed if it is among \a aShownPanels, else \a aPreferred if it
     * is, else the first of them, else nothing (an empty name).
     */
    static wxString PanelToFocus( const wxString& aLastUsed, const wxString& aPreferred,
                                  const std::vector<wxString>& aShownPanels );

    /**
     * Whether a key press is \a aHotKey, as a hotkey is written (modifiers added to the key code: MD_SHIFT + WXK_F5).
     * No hotkey (0) is never pressed.
     */
    static bool IsHotKeyPress( int aHotKey, int aKeyCode, bool aIsShiftDown, bool aIsCtrlDown, bool aIsAltDown );

    /// Takes the keys the panels claim (#AddKeyClaim), ahead of every key handler of the frame
    bool TryBefore( wxEvent& aEvent ) override;

    /**
     * Claim keys for a panel while the focus is in it, ahead of the frame's own keys (#917).
     *
     * There is no way to take a claim back: a panel is made once and lives as long as its frame. A claim whose panel is
     * gone all the same is never asked, and asserts in a debug build.
     *
     * @param aPanel is the panel's window, in one of the frame's panes.
     * @param aTakesKey says whether the panel takes a key. It changes nothing, as it may be asked twice for one key.
     * @param aAct acts on a key the panel takes. The key goes nowhere else.
     */
    void AddKeyClaim( wxWindow* aPanel, std::function<bool( const KEY_PRESS&, const FOCUS_FACTS& )> aTakesKey,
                      std::function<void( const KEY_PRESS& )> aAct );

    static const wxString PropertiesPaneName() { return wxS( "PropertiesManager" ); }

    static const wxString NetInspectorPanelName() { return wxS( "NetInspector" ); }


    void ToggleGitCommitPane();

    /// Attach the git session if needed and refresh the version-control pane, when it is shown.
    /// Editors call this after a save so the pane reflects the change without waiting for a git
    /// operation to broadcast a refresh.
    void RefreshGitCommitPane();

    bool IsGitCommitPaneShown();

    static const wxString DesignBlocksPaneName() { return wxS( "DesignBlocks" ); }

    static const wxString RemoteSymbolPaneName() { return wxS( "RemoteSymbol" ); }

    static const wxString AppearancePanelName() { return wxS( "LayersManager" ); }

    /**
     * Fetch an item by KIID.  Frame-type-specific implementation.
     */
    virtual EDA_ITEM* ResolveItem( const KIID& aId [[maybe_unused]],
                                   bool        aAllowNullptrReturn [[maybe_unused]] = false ) const
    {
        return nullptr;
    }

    /**
     * Use to start up the GAL drawing canvas.
     */
    virtual void ActivateGalCanvas();

    /**
     * Change the current rendering backend.
     */
    virtual void SwitchCanvas( EDA_DRAW_PANEL_GAL::GAL_TYPE aCanvasType );

    /**
     * Keep every frame off a canvas for this session without changing the saved preference.
     */
    static void SetCanvasFailed( EDA_DRAW_PANEL_GAL::GAL_TYPE aCanvas ) { m_failedCanvases.insert( aCanvas ); }

    static bool CanvasFailed( EDA_DRAW_PANEL_GAL::GAL_TYPE aCanvas ) { return m_failedCanvases.contains( aCanvas ); }

    /**
     * Return a pointer to GAL-based canvas of given EDA draw frame.
     *
     * @return Pointer to GAL-based canvas.
     */
    virtual EDA_DRAW_PANEL_GAL* GetCanvas() const { return m_canvas; }
    void                        SetCanvas( EDA_DRAW_PANEL_GAL* aPanel ) { m_canvas = aPanel; }

    wxWindow* GetToolCanvas() const override { return GetCanvas(); }

    /**
     * The holder of the tools that act on what the person can see in the frame's document area, or nullptr when none
     * do (another document's content is shown). It is the frame itself while its canvas is shown; a frame that can
     * show something else in the canvas's place (the PCB editor's 3D view) names that view. The footprint and symbol
     * editors, which hide the canvas while nothing is open, name themselves then too.
     */
    virtual TOOLS_HOLDER* GetShownToolsHolder() const;

    void ClearToolbarControl( int aId ) override;

    /**
     * Return a reference to the gal rendering options used by GAL for rendering.
     */
    GAL_DISPLAY_OPTIONS_IMPL& GetGalDisplayOptions() { return m_galDisplayOptions; }

    void RefreshCanvas() override { GetCanvas()->Refresh(); }

    /**
     * Return bounding box of document with option to not include some items.
     *
     * Used most commonly by "Zoom to Fit" and "Zoom to Objects".  In Eeschema for "Zoom to Fit"
     * it's passed "true" to include drawing sheet border, and "false" by "Zoom To Objects" to
     * ignore drawing sheet border.  In Pcbnew, false makes it ignore any items outside the PCB
     * edge such as fabrication notes.
     *
     * @param aIncludeAllVisible True to include everything visible in bbox calculations,
     *                           false to ignore some visible items (program dependent).
     * @return Bounding box of the document (ignoring some items as requested).
     */
    virtual const BOX2I GetDocumentExtents( bool aIncludeAllVisible = true ) const;

    /**
     * Redraw the menus and what not in current language.
     */
    void ShowChangedLanguage() override;

    HOTKEY_CYCLE_POPUP* GetHotkeyPopup() { return m_hotkeyPopup; }

    virtual void CreateHotkeyPopup();


    /**
     * Save the current view as an image file.
     *
     * @param aFileName The file name to save the image.  This will overwrite an existing file.
     * @param aBitmapType The type of bitmap create as defined by wxImage.
     * @return True if the file was successfully saved or false if the file failed to be saved.
     */
    bool SaveCanvasImageToFile( const wxString& aFileName, BITMAP_TYPE aBitmapType );

    /**
     * Handler for activating an API plugin (via toolbar or menu).
     */
    virtual void OnApiPluginInvoke( wxCommandEvent& aEvent );

    virtual PLUGIN_ACTION_SCOPE PluginActionScope() const { return PLUGIN_ACTION_SCOPE::INVALID; }

    static bool IsPluginActionButtonVisible( const PLUGIN_ACTION& aAction, APP_SETTINGS_BASE* aCfg );

    /**
     * Return ordered list of plugin actions for display in the toolbar.
     *
     * Must be static at the moment because this needs to be called from the preferences dialog,
     * which can exist without the frame in question actually being created.
     *
     * @param aScope is the scope of the plugins to get.
     * @param aCfg is the settings to read the plugin ordering from.
     */
    static std::vector<const PLUGIN_ACTION*> GetOrderedPluginActions( PLUGIN_ACTION_SCOPE aScope,
                                                                      APP_SETTINGS_BASE*  aCfg );

    /**
     * Append actions from API plugins to the given menu.
     *
     * @param aMenu is the menu to add the plugin actions to
     * @return the number of actions added to the menu
     */
    size_t AddApiPluginMenuItems( ACTION_MENU* aMenu );

    /**
     * Append actions from API plugins to the given toolbar.
     *
     * @param aToolbar is the toolbar to add the plugins to
     */
    virtual void AddApiPluginTools( ACTION_TOOLBAR* aToolbar );

    DECLARE_EVENT_TABLE()

protected:
#ifdef __WXMSW__
    /**
     * Give the tools a Ctrl chord typed while only the menu bar is active, which the menu loop would swallow.
     */
    WXLRESULT MSWWindowProc( WXUINT aMessage, WXWPARAM aWParam, WXLPARAM aLParam ) override;
#endif

    /**
     * The part of the mouse preset that lives in the editor's own settings, applied once on the same terms.
     *
     * @return true when it was applied by this call.
     */
    virtual bool applyEditorMousePresetOnce() { return false; }

    void configureToolbars() override;

    virtual void SetScreen( BASE_SCREEN* aScreen ) { m_currentScreen = aScreen; }

    void unitsChangeRefresh() override;

    void setupUIConditions() override;

    /// The action that starts the arc tool in @a aMode, or nullptr in a frame without an arc tool.
    virtual const TOOL_ACTION* drawArcAction( ARC_DRAW_MODE aMode [[maybe_unused]] ) const { return nullptr; }

    /**
     * Check each arc mode's tool action while the arc tool runs in that mode.
     *
     * @param aDrawArc is the arc tool action without a mode; its name must begin every arc tool action's name.
     * @param aEnable enables the arc tool actions.
     */
    void setArcModeConditions( const TOOL_ACTION& aDrawArc, const std::function<bool( const SELECTION& )>& aEnable );

    void syncToolbarSelections() override;

    void setupUnits( APP_SETTINGS_BASE* aCfg );

    void updateStatusBarWidths();

    std::vector<wxWindow*> findDialogs();

    /**
     * Determine the canvas type to load (with prompt if required) and initializes #m_canvasType.
     */
    virtual void resolveCanvasType();

    /**
     * Return the canvas type stored in the application settings.
     */
    EDA_DRAW_PANEL_GAL::GAL_TYPE loadCanvasTypeSetting();

    /**
     * Store the canvas type in the application settings.
     */
    bool saveCanvasTypeSetting( EDA_DRAW_PANEL_GAL::GAL_TYPE aCanvasType );

    /**
     * Handle a window activation event.
     */
    virtual void handleActivateEvent( wxActivateEvent& aEvent );
    void         onActivate( wxActivateEvent& aEvent );

    wxSocketServer* m_socketServer;

    /// Prevents opening same file multiple times.
    std::unique_ptr<LOCKFILE> m_file_checker;

    COLOR4D m_gridColor;    // Grid color
    COLOR4D m_drawBgColor;  // The background color of the draw canvas; BLACK for
                            // Pcbnew, BLACK or WHITE for Eeschema
    int m_undoRedoCountMax; // Default Undo/Redo command Max depth, to be handed
                            // to screens
    bool m_polarCoords;     // For those frames that support polar coordinates

    // Show the drawing sheet (border & title block).
    bool m_showBorderAndTitleBlock;

    wxChoice*   m_gridSelectBox;
    wxChoice*   m_zoomSelectBox;
    int         m_zoomCustomEntry; // index of the non-preset zoom entry, or wxNOT_FOUND
    wxCheckBox* m_overrideLocksCb;

    std::unique_ptr<EDA_SEARCH_DATA> m_findReplaceData;
    wxArrayString                    m_findStringHistoryList;
    wxArrayString                    m_replaceStringHistoryList;

    EDA_MSG_PANEL* m_messagePanel;
    int            m_msgFrameHeight;

    COLOR_SETTINGS*      m_colorSettings;
    SEARCH_PANE*         m_searchPane;
    PROPERTIES_PANEL*    m_propertiesPanel;
    NET_INSPECTOR_PANEL* m_netInspectorPanel;
    GIT_COMMIT_PANE*     m_gitCommitPane;

    HOTKEY_CYCLE_POPUP* m_hotkeyPopup;

    /// The current canvas type.
    EDA_DRAW_PANEL_GAL::GAL_TYPE m_canvasType;

    /// Adds what the key router asks about this editor's document tabs (#917); a frame without tabs adds nothing
    virtual void addTabKeyFacts( FRAME_FACTS& aFacts ) const;

    /// Whether a list in this editor passes plain letters on to the commands (FRAME_FACTS::doListsPassLetters)
    virtual bool doListsPassLetters() const { return false; }

    /// Steps to the next or previous document tab or closes the active one, as the key router decided (#917)
    virtual void doTabKey( const KEY_ROUTE& aRoute );

    /// Step the frame's tabs, forward or back; a frame with tabs overrides it.
    virtual void stepDocumentTab( bool ) {}

    /**
     * Add View > Next Tab and Previous Tab, with Control+Tab and Control+Shift+Tab as their key equivalents, on macOS
     * only; elsewhere add nothing (#493).
     *
     * Cocoa takes Control+Tab for its key-view loop before wxWidgets makes a key event of it, so the frames' char
     * hooks never see the Tab there. A menu key equivalent is matched first. On Linux and Windows the char hooks keep
     * the keys, and GTK refuses WXK_TAB as a menu accelerator anyway.
     */
    void addDocumentTabMenuItems( ACTION_MENU& aParent );

    /// Gives a key to the panel with the focus if it claims it (#AddKeyClaim)
    bool takeClaimedKey( wxKeyEvent& aEvent );

    /// True when the keyboard focus is in the Appearance panel or one of its children.
    virtual bool isFocusInAppearancePanel() const { return false; }

    /** The canvases that have failed in any EDA_DRAW_FRAME this session */
    static std::set<EDA_DRAW_PANEL_GAL::GAL_TYPE> m_failedCanvases;

private:
    /// The pane of a shown panel that holds \a aWindow, or nullptr (see #IsPanelPane)
    const wxAuiPaneInfo* panelPaneContaining( wxWindow* aWindow );

    /// Notes the panel and the control in it that take the focus, for #SwitchPanelFocus
    void onChildFocus( wxChildFocusEvent& aEvent );

    /// What the key router asks about the window with the focus (#917)
    FOCUS_FACTS focusFactsOf( wxWindow* aFocused );

    /// Asks the key router where a key goes, and sends it there (#917). The keys that panels claim and the view
    /// switchers' keys are taken earlier.
    void onRoutedKey( wxKeyEvent& aEvent );

    /// View > Next Tab and Previous Tab (macOS)
    void onDocumentTabMenu( wxCommandEvent& aEvent );

    /// Sends Ctrl+\a aKey, which the menu loop took (#MenuBarChordKey), where a chord typed with the same focus goes
    void forwardMenuBarChord( int aKey, bool aIsShiftDown );

    BASE_SCREEN*        m_currentScreen; ///< current used SCREEN
    EDA_DRAW_PANEL_GAL* m_canvas;

    /// This the frame's interface to setting GAL display options.
    GAL_DISPLAY_OPTIONS_IMPL m_galDisplayOptions;

    int m_lastToolbarIconSize;

    std::set<wxString>  m_panesHiddenByToggle; ///< the panels the last #ToggleAllPanes hid, by pane name
    wxString            m_lastFocusedPaneName; ///< the panel that last had the focus
    wxWeakRef<wxWindow> m_lastFocusedControl;  ///< the control in it that had the focus

    /// The keys a panel claims (#AddKeyClaim). A KEY_CLAIM names the panel's pane, known only once the panel is docked.
    struct PANEL_KEY_CLAIM
    {
        wxWeakRef<wxWindow>                                         panel;
        std::function<bool( const KEY_PRESS&, const FOCUS_FACTS& )> takesKey;
        std::function<void( const KEY_PRESS& )>                     act;
    };

    std::vector<PANEL_KEY_CLAIM> m_keyClaims;
};

#endif // DRAW_FRAME_H_
