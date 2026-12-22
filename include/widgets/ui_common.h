/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file ui_common.h
 * Functions to provide common constants and other functions to assist
 * in making a consistent UI
 */

#ifndef UI_COMMON_H
#define UI_COMMON_H

#include <kicommon.h>
#include "report_severity.h" // enum SEVERITY
#include <wx/defs.h>
#include <wx/string.h>
#include <wx/font.h>

class wxBitmapBundle;
class wxHyperlinkCtrl;
class wxSize;
class wxTextCtrl;
class wxTextEntry;
class wxWindow;
class wxMenuItem;
class wxMenu;
class wxNotebook;

/**
 * Used for holding indeterminate values, such as with multiple selections
 * holding different values or controls which do not wish to set a value.
 */
#define INDETERMINATE_STATE _( "-- mixed values --" )
#define INDETERMINATE_ACTION _( "-- leave unchanged --" )

namespace KIUI
{

const int c_IndicatorSizeDIP = 10;


/**
 * Get the standard margin around a widget in the KiCad UI
 * @return margin in pixels
 */
KICOMMON_API int GetStdMargin();

/**
 * Return the size of @a aSingleLine of text when it is rendered in @a aWindow
 * using whatever font is currently set in that window.
 */
KICOMMON_API wxSize GetTextSize( const wxString& aSingleLine, wxWindow* aWindow );

KICOMMON_API wxFont GetMonospacedUIFont( int aRelativeSize = 0 );

KICOMMON_API wxFont GetControlFont( wxWindow* aWindow );
KICOMMON_API wxFont GetInfoFont( wxWindow* aWindow );
KICOMMON_API wxFont GetSmallInfoFont( wxWindow* aWindow );
KICOMMON_API wxFont GetDockedPaneFont( wxWindow* aWindow );
KICOMMON_API wxFont GetStatusFont( wxWindow* aWindow );

/**
 * Set the minimum pixel width on a text control in order to make a text
 * string be fully visible within it.
 *
 * The current font within the text control is considered.  The text can come either from
 * the control or be given as an argument.  If the text control is larger than needed, then
 * nothing is done.
 *
 * @param aCtrl the text control to potentially make wider.
 * @param aString the text that is used in sizing the control's pixel width.
 * If NULL, then
 *   the text already within the control is used.
 * @return true if the \a aCtrl had its size changed, else false.
 */
KICOMMON_API bool EnsureTextCtrlWidth( wxTextCtrl* aCtrl, const wxString* aString = nullptr );

/**
 * Select the number (or "?") in a reference for ease of editing.
 */
KICOMMON_API void SelectReferenceNumber( wxTextEntry* aTextEntry );

/**
 * Ellipsize text (at the end) to be no more than 1/3 of the window width.
 *
 * @return shortened text ending with an ellipsis.
 */
KICOMMON_API wxString EllipsizeStatusText( wxWindow* aWindow, const wxString& aString );

/**
 * Ellipsize text (at the end) to be no more than 36 characters.
 *
 * @return shortened text ending with an ellipsis.
 */
KICOMMON_API wxString EllipsizeMenuText( const wxString& aString );

/**
 * Break text into lines no wider than aWidth pixels in aWindow's font.
 *
 * Lines break at spaces, and between characters in a word too wide to fit, so text written without spaces
 * keeps every character.  wxStaticText::Wrap() leaves such a word whole.  A path or URL too wide to fit is
 * ellipsized in the middle instead, since breaking it would hide where it ends.
 */
KICOMMON_API wxString WrapText( wxWindow* aWindow, const wxString& aText, int aWidth );

/// What a control is, to the code that decides whether a key typed in it is its own (#917).
enum class CONTROL_KIND
{
    OTHER,     ///< a button, a tab strip, a panel, a canvas, or no control
    TEXT_BOX,  ///< a text box, a search box or a code editor
    COMBO_BOX, ///< a wxComboBox, whether or not its text can be typed
    SPIN_BOX,
    CHECK_BOX,
    RADIO_BUTTON,
    CHOICE,
    LIST_BOX,
    SLIDER,
    KEYED_INPUT, ///< a control drawn by Kictium that is named #s_KeyedInputName
    DATA_VIEW,
    LIST_CONTROL,
    TREE,
    GRID,
    PROPERTY_GRID
};


/**
 * What each kind of control does with the keys and the focus. This is the one place that says so: the functions below
 * and the tool dispatcher read it.
 *
 * The columns disagree for a list control, a tree, a grid and a property grid: in a panel of the board and schematic
 * editors they keep their keys (#doesKeepKeysInside), and where the dispatcher alone decides, as in the footprint and
 * symbol editors, they do not (#isInputControl).
 */
struct CONTROL_TRAITS
{
    /// It holds the focus when the pointer enters the canvas, and the tool dispatcher leaves it its keys.
    bool isInputControl;

    /// It takes typed text, so it keeps the function keys too.
    bool doesTakeText;

    /// It and the windows inside it keep the letters and the Ctrl chords from the canvas. (A control that takes text
    /// keeps its own whatever this says.)
    bool doesKeepKeysInside;

    /// It is an input control that uses neither a letter, a digit nor a Ctrl chord, so the dispatcher takes those.
    bool doesPassLettersAndChords;
};


/// The kind of one window by itself, whatever it is inside. OTHER for null.
KICOMMON_API CONTROL_KIND ControlKindOf( const wxWindow* aWindow );

KICOMMON_API CONTROL_TRAITS TraitsOf( CONTROL_KIND aKind );

/**
 * Check if a input control has focus.
 *
 * @param aFocus Control that has focus, if null, wxWidgets will be queried
 */
KICOMMON_API bool IsInputControlFocused( wxWindow* aFocus = nullptr );

/**
 * Check if a control that takes typed text has focus (a text box, a search box, a code editor, a spin box). A check box,
 * a choice or a list is an input control (#IsInputControlFocused) but takes no text.
 *
 * @param aFocus Control that has focus, if null, wxWidgets will be queried
 */
KICOMMON_API bool IsTextInputFocused( wxWindow* aFocus = nullptr );

/**
 * Check if the focus is in a control that uses plain letters and Ctrl chords itself: a control that takes typed text, a
 * list, a choice, a grid (its cell editors too), a property grid (its editors too), a tree or a data view. A check box,
 * a button, a tab strip or the frame itself is not one: the editor's keys act with the focus there.
 *
 * A property grid with the focus on the grid itself, no editor open (after Esc, say), keeps only the chords it binds
 * (#DoesPropertyGridKeepKey): the other Ctrl chords (Ctrl+Z) are the editor's, not the grid's (#480).
 *
 * @param aFocus Control that has focus, if null, wxWidgets will be queried
 * @param aKeyCode Key pressed, or WXK_NONE when not known (a property grid then keeps every key)
 * @param aModifiers wxMOD_* flags held with the key
 */
KICOMMON_API bool IsKeyConsumerFocused( wxWindow* aFocus = nullptr, int aKeyCode = WXK_NONE,
                                        int aModifiers = wxMOD_NONE );

/**
 * Decide whether a property grid keeps a key for itself. With an editor open it keeps every key. With the focus on the
 * grid itself it keeps the plain keys (they navigate or start an edit) and the clipboard chords it binds (Ctrl+C,
 * Ctrl+V, Ctrl+Insert, Shift+Insert), and passes the other Ctrl chords on to the editor (Ctrl+Z).
 *
 * @param aIsEditorFocused True when the focus is in a property editor (or any window inside the grid).
 * @param aKeyCode Key pressed, or WXK_NONE when not known (the grid then keeps it).
 * @param aModifiers wxMOD_* flags held with the key.
 */
KICOMMON_API bool DoesPropertyGridKeepKey( bool aIsEditorFocused, int aKeyCode, int aModifiers );

/**
 * Check if a input control has focus.
 *
 * @param aControl is the control to test if editable.
 * @return True if control is input and editable OR control is not a input. False if control is
 *         input and not editable.
 */
KICOMMON_API bool IsInputControlEditable( wxWindow* aControl );

KICOMMON_API bool IsModalDialogFocused();

/**
 * Makes a window read-only.  Does some extra work over wxWindow::Disable() to make sure you
 * can still scroll around in sub-windows.
 */
KICOMMON_API void Disable( wxWindow* aWindow );

/**
 * Keep a hyperlink in the system link colour across a light or dark switch.
 *
 * The generic control used on macOS fixes its colours when created.  Native controls elsewhere
 * follow the theme already, so there this does nothing.
 */
KICOMMON_API void FollowSystemLinkColour( wxHyperlinkCtrl* aLink );

KICOMMON_API extern const wxString s_FocusStealableInputName;

/**
 * The name of a control drawn by Kictium that keeps the keys while it has the focus, as a choice does, though wx has
 * no class to tell it by (ROW_CHOICE_CONTROL): IsInputControlFocused() counts it, so the canvas does not take the
 * focus from it when the pointer enters.
 */
KICOMMON_API extern const wxString s_KeyedInputName;


/**
 * Add a bitmap to a menuitem.
 *
 * It is added only if use images in menus config option allows it.  For wxITEM_CHECK
 * or wxITEM_RADIO menuitems, the bitmap is added only on Windows, other platforms do
 * not support it
 *
 * @param aMenu is the menuitem.
 * @param aImage is the icon to add to aMenu.
 */
KICOMMON_API void AddBitmapToMenuItem( wxMenuItem* aMenu, const wxBitmapBundle& aImage );


/**
 * Create and insert a menu item with an icon into \a aMenu.
 *
 * @param aMenu is the menu to add the new item.
 * @param aId is the command ID for the new menu item.
 * @param aText is the string for the new menu item.
 * @param aImage is the icon to add to the new menu item.
 * @param aType is the type of menu :wxITEM_NORMAL (default), wxITEM_CHECK ...
 * @return a pointer to the new created wxMenuItem.
 */
KICOMMON_API wxMenuItem* AddMenuItem( wxMenu* aMenu, int aId, const wxString& aText, const wxBitmapBundle& aImage,
                                      wxItemKind aType = wxITEM_NORMAL );


/**
 * Create and insert a menu item with an icon and a help message string into \a aMenu.
 *
 * @param aMenu is the menu to add the new item.
 * @param aId is the command ID for the new menu item.
 * @param aText is the string for the new menu item.
 * @param aHelpText is the help message string for the new menu item.
 * @param aImage is the icon to add to the new menu item.
 * @param aType is the type of menu :wxITEM_NORMAL (default), wxITEM_CHECK ...
 * @return a pointer to the new created wxMenuItem.
 */
KICOMMON_API wxMenuItem* AddMenuItem( wxMenu* aMenu, int aId, const wxString& aText, const wxString& aHelpText,
                                      const wxBitmapBundle& aImage, wxItemKind aType = wxITEM_NORMAL );


/**
 * Create and insert a menu item with an icon into \a aSubMenu in \a aMenu.
 *
 * @param aMenu is the menu to add the new submenu item.
 * @param aSubMenu is the submenu to add the new menu.
 * @param aId is the command ID for the new menu item.
 * @param aText is the string for the new menu item.
 * @param aImage is the icon to add to the new menu item.
 * @return a pointer to the new created wxMenuItem,
 */
KICOMMON_API wxMenuItem* AddMenuItem( wxMenu* aMenu, wxMenu* aSubMenu, int aId, const wxString& aText,
                                      const wxBitmapBundle& aImage );


/**
 * Create and insert a menu item with an icon and a help message string into
 * \a aSubMenu in \a aMenu.
 *
 * @param aMenu is the menu to add the new submenu item.
 * @param aSubMenu is the submenu to add the new menu.
 * @param aId is the command ID for the new menu item.
 * @param aText is the string for the new menu item.
 * @param aHelpText is the help message string for the new menu item.
 * @param aImage is the icon to add to the new menu item.
 * @return a pointer to the new created wxMenuItem.
 */
KICOMMON_API wxMenuItem* AddMenuItem( wxMenu* aMenu, wxMenu* aSubMenu, int aId, const wxString& aText,
                                      const wxString& aHelpText, const wxBitmapBundle& aImage );
} // namespace KIUI

KICOMMON_API SEVERITY SeverityFromString( const wxString& aSeverity );

KICOMMON_API wxString SeverityToString( const SEVERITY& aSeverity );

KICOMMON_API int FindNotebookPage( wxNotebook* aNotebook, wxWindow* aChildWindow );

#endif // UI_COMMON_H
