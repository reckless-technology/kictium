/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2020 Ian McInerney <Ian.S.McInerney at ieee.org>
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

#ifndef KIPLATFORM_UI_H_
#define KIPLATFORM_UI_H_

#include <functional>

#include <wx/cursor.h>
#include <wx/string.h>

class wxChoice;
class wxDataViewColumn;
class wxDataViewCtrl;
class wxDialog;
class wxKeyEvent;
class wxNonOwnedWindow;
class wxTopLevelWindow;
class wxWindow;

namespace KIPLATFORM
{
namespace UI
{
    /**
         * Determine if the desktop interface is currently using a dark theme or a light theme.
         *
         * @return true if a dark theme is being used.
         */
    bool IsDarkTheme();

    wxColour GetDialogBGColour();

    /**
         * Make the font files in a directory available to the toolkit for this process, without installing them.
         * Called before SetInterfaceFontFamily() with the bundled house fonts (see KICAD_HOUSE_FONTS).
         *
         * wxGTK: nothing to do, because Pango reads the fontconfig that KiCad has already added the directory to.
         * wxMSW and wxOSX: each .ttf and .otf in the directory is registered with the OS font system for this
         * process alone (it does not read fontconfig): AddFontResourceEx( FR_PRIVATE ) on Windows, through
         * wxFont::AddPrivateFont() where wx is built with wxUSE_PRIVATE_FONTS, and CoreText on macOS.
         *
         * @param aDirectory is the directory of the bundled fonts, with a trailing separator.
         */
    void RegisterPrivateFonts( const wxString& aDirectory );

    /**
         * Use the given family for the interface font of this process, keeping the size and style the system
         * chose. On wxGTK the setting has application priority, so it holds over the desktop's own (XSETTINGS)
         * font. Does nothing if the family is not available or if there is no display.
         *
         * Only for the Reckless build's house font (see KICAD_HOUSE_FONTS).
         *
         * wxOSX: there is no GUI default font to set, so this only resolves the family and remembers it for
         * ApplyInterfaceFont() and GetInterfaceFontFamily().
         * wxMSW: the same, because its GUI default font is the system's message font and has no setter.
         *
         * @param aFamily is the font family, for example "Noto Serif".
         */
    void SetInterfaceFontFamily( const char* aFamily );

    /**
         * Give a top-level window the interface font chosen by SetInterfaceFontFamily(), at the system size, so
         * the controls made in it afterwards inherit it. Call it in the window's constructor, before its
         * children are made. Does nothing if no family was set or it did not resolve.
         *
         * wxGTK: nothing to do, because the family is the toolkit's own default font already.
         * wxOSX: needed, because a control without a font of its own takes the system font when it is made,
         * unless its parent passes one down.
         * wxMSW: needed for the same reason. Dialogs made with the window as their parent inherit it too. Native
         * menus and the title bar keep the system's font.
         *
         * @param aTopLevel is the frame or dialog being constructed.
         */
    void ApplyInterfaceFont( wxWindow* aTopLevel );

    /**
         * @return the interface font family SetInterfaceFontFamily() applied, or an empty string if none did
         *         (not called, or the family did not resolve).
         */
    wxString GetInterfaceFontFamily();

    /**
         * Pass the current focus to the window. On OSX this will forcefully give the focus to
         * the desired window, while on MSW and GTK it will simply call the wxWidgets SetFocus()
         * function.  On GTK under Wayland it asks for activation of a shown top-level window
         * and passes the focus as SetFocusWhenActive() does.
         *
         * @param aWindow is the window to pass focus to
         */
    void ForceFocus( wxWindow* aWindow );

    /**
         * Check to see if the given window is the currently active window (e.g. the window
         * in the foreground the user is interacting with).
         *
         * @param aWindow is the window to check
         */
    bool IsWindowActive( wxWindow* aWindow );

    /**
         * Check whether the platform's own keyboard focus is in the window or in a native widget inside it. On GTK a
         * control such as wxChoice gives the focus to an inner widget wxWidgets does not watch, so wxWindow::FindFocus()
         * can return null while the control has the focus. On MSW and OSX this is the window's HasFocus().
         *
         * @param aWindow is the window to check
         */
    bool HasNativeFocusWithin( wxWindow* aWindow );

    /**
         * Run a function that may change the focus inside a window's top-level window.
         *
         * On Wayland, wxWidgets presents an inactive top-level window when one of its children
         * is focused.  Presenting a window that is already mapped can make GTK commit a released
         * buffer, which unmaps the window for good.  So on GTK under Wayland, when the top-level
         * window is shown but not active, or still has functions waiting, the function runs from
         * the event loop after its next activation, after the ones already waiting.  It is dropped
         * if the window is destroyed first.  Otherwise it runs now.
         *
         * @param aWindow is the window, or a child of the top-level window, the function focuses
         * @param aFunction is the function to run
         */
    void RunWhenActive( wxWindow* aWindow, std::function<void()> aFunction );

    /**
         * Give the focus to a window through RunWhenActive().  A later request in the same
         * top-level window replaces one that is still waiting.
         *
         * @param aWindow is the window to pass focus to
         */
    void SetFocusWhenActive( wxWindow* aWindow );

    /**
         * Raise a shown top-level window without presenting it where presenting is unsafe.
         *
         * On GTK under Wayland this asks the compositor to activate the shown top-level window
         * of \a aWindow instead of calling gtk_window_present() (see RunWhenActive()).
         *
         * @return true if the request was handled, false if the caller should Raise() the window.
         */
    bool ActivateWithoutPresenting( wxWindow* aWindow );

    /**
         * Move a window's parent to be the top-level window and force the window to be on top.
         *
         * This only has an affect for OSX, it is a NOP for GTK and MSW.
         *
         * Apple in its infinite wisdom will raise a disabled window before even passing
         * us the event, so we have no way to stop it.  Instead, we must set an order on
         * the windows so that the quasi-modal will be pushed in front of the disabled
         * window when it is raised.
         *
         * @param aWindow is the window to reparent
         */
    void ReparentModal( wxNonOwnedWindow* aWindow );

    void ReparentWindow( wxNonOwnedWindow* aWindow, wxTopLevelWindow* aParent );

    /**
         * Keep a window's buttons from taking Command-letter keys on macOS (#552).
         *
         * wxWidgets on macOS makes a button's mnemonic a key equivalent: a button labelled "&Apply" is pressed by
         * Command-A, so Command-A in a text field of a dialog with Apply applies the dialog instead of selecting the
         * text, and in the same way "&Save" takes Command-S, "&Help" Command-H (Hide on macOS), "&OK" Command-O, "&Yes"
         * and "&No" Command-Y and Command-N, and a label of a dialog's own such as "&Add" its letter. wxWidgets spares
         * only Cancel's Command-C (in English: "&Abbrechen" took Command-A in German). A Mac has no mnemonics to show
         * (the underline is never drawn), so this takes the mnemonic out of the label of every button in the window and
         * its children, and with it the key equivalent; the default button keeps Return, which wxWidgets never replaces
         * with a mnemonic. Other platforms keep their mnemonics, Alt-letter keys there, which a text field does not use.
         *
         * @param aWindow is the window whose buttons, and its children's, lose their mnemonics
         */
    void FixupButtonCmdKeyCollisions( wxWindow* aWindow );

    /**
         * Checks if we designated a stock cursor for this OS as "OK" or else we may need to load a custom one
         *
         * @param aCursor is wxStockCursor we want to see if its acceptable
         */
    bool IsStockCursorOk( wxStockCursor aCursor );

    /**
         * Configure a wxChoice control to support a lot of entries by disabling functionality that makes
         * adding new items become very expensive.
         *
         * @param aChoice is the choice box to modify
         */
    void LargeChoiceBoxHack( wxChoice* aChoice );

    /**
         * Configure a wxChoice control to ellipsize the shown text in the button with the ellipses
         * placed at the end of the string.
         *
         * @param aChoice is the choice box to ellipsize
         */
    void EllipsizeChoiceBox( wxChoice* aChoice );

    /**
         * The width a choice needs to show its widest item whole, as the platform draws it.
         *
         * wxOSX: the native pop-up's own width for its widest item in its own font. wx's best width budgets four
         * average character widths for the pop-up's arrow and margins, and macOS needs more (#632).
         * wxGTK, wxMSW: wx's best width.
         *
         * @param aChoice is the choice to measure.
         * @return the width in the choice's own pixels.
         */
    int GetChoiceFittingWidth( const wxChoice* aChoice );

    /**
         * Widen each choice under a window that wx would size to its widest item but too narrow for the platform
         * to draw it whole, to GetChoiceFittingWidth(). A choice given a minimum narrower than its best size keeps
         * it: it is narrow by design. Call it once a window's choices hold their items, then lay the window out.
         *
         * wxGTK, wxMSW: nothing to do, because wx's best width already holds the widest item.
         *
         * @param aRoot is the window whose descendants are fitted.
         * @return true if any choice's minimum size changed.
         */
    bool FitChoicesToLabels( wxWindow* aRoot );

    /**
         * Tries to determine the pixel scaling factor currently in use for the window.  Under wx3.0, GTK
         * fails to properly detect the scale factor.
         * @param aWindow pointer to the window to check
         * @return Pixel scale factor in use, defaulting to the wxWidgets method
         */
    double GetPixelScaleFactor( const wxWindow* aWindow );

    /**
         * Tries to determine the content scaling factor currently in use for the window.
         * The content scaling factor is typically settable by the user and may differ from the
         * pixel scaling factor.
         */
    double GetContentScaleFactor( const wxWindow* aWindow );

    /**
         * Return the refresh rate in Hz of the display showing most of the window, or 0 if unknown.
         */
    double GetDisplayRefreshRate( const wxWindow* aWindow );

    /**
         * Return the background and foreground colors for info bars in the current scheme
         */
    void GetInfoBarColours( wxColour& aFGColour, wxColour& aBGColour );

    /**
         * Create a window for widgets that are shown over a canvas without taking space from it.
         *
         * This is only needed where a child of the canvas cannot be drawn above its OpenGL
         * surface.  The window stays at the top left corner of the canvas and above its surface,
         * and the caller sets its size and shows it.
         *
         * @param aCanvas is the window to cover, which owns the new window
         * @return the window, or nullptr if the widgets can be children of the canvas
         */
    wxWindow* CreateCanvasOverlay( wxWindow* aCanvas );

    /**
         * Tries to determine the size of the viewport of a scrollable widget (wxDataViewCtrl, wxGrid)
         * that won't be obscured by scrollbars.
         * @param aWindow pointer to the scrollable widget to check
         * @return Viewport size that won't be obscured by scrollbars
         */
    wxSize GetUnobscuredSize( const wxWindow* aWindow );

    /**
         * Used to set overlay/non-overlay scrolling mode in a window.
         * Implemented only on GTK.
         */
    void SetOverlayScrolling( const wxWindow* aWindow, bool overlay );

    /**
         * If the user has disabled icons system-wide, we check that here
         */
    bool AllowIconsInMenus();

    /**
         * Return whether wxGetKeyState() can query ordinary keys, beyond modifiers and lock keys.
         * On GTK, this requires an active X11 display.
         */
    bool SupportsKeyState();

    wxKeyEvent GetNativePopupDismissalEvent();

    bool PrepareChoicePopup( wxWindow* aControl );

    /**
         * Returns the mouse position in screen coordinates.
         * If we've just warped the cursor, returns the new coordinates.
         */
    wxPoint GetMousePosition();

    /**
         * Move the mouse cursor to a specific position relative to the window
         * @param aWindow Window in which to position to mouse cursor
         * @param aX destination x position
         * @param aY destination y position
         * @return true if the warp was successful
         */
    bool WarpPointer( wxWindow* aWindow, int aX, int aY );

    /**
         * Configures the IME mode of a given control handle
         */
    void ImmControl( wxWindow* aWindow, bool aEnable );

    /**
         * Asks the IME to cancel
         */
    void ImeNotifyCancelComposition( wxWindow* aWindow );

    /**
         * On Wayland, restricts the pointer movement to a rectangle slightly bigger than the given `wxWindow`.
         * This way, the cursor doesn't exit the (bigger) application window and we retain control on it.
         * Required to make the infinite mouse-drag work with fast movement.
         * See https://gitlab.com/kicad/code/kicad/-/issues/7207#note_1562089503
         * @param aWindow Window in which to position to mouse cursor
         * @return true if infinite panning is supported
         */
    bool InfiniteDragPrepareWindow( wxWindow* aWindow );

    /**
         * On Wayland, allows the cursor to freely move again after a drag (see `InfiniteDragPrepareWindow`).
         */
    void InfiniteDragReleaseWindow();

    /**
         * Prepare a top-level window for reliable position round-tripping.
         *
         * On GTK/X11, default window gravity lets window-manager decorations affect the
         * coordinates returned by wxWindow::GetPosition().  Some window managers, notably
         * i3, can then shift a restored top-level window each time it is shown.  Other
         * platforms are nops.
         *
         * @param aWindow window to prepare
         */
    void StabilizeWindowPosition( wxWindow* aWindow );

    /**
         * Return the point that wxWindow::Move() needs to put a stabilized window back where it is.
         *
         * Static gravity makes GTK place a window by its client origin, while GetPosition() reports
         * the origin of the decorations.  On GTK the point is pulled down and right as needed to put
         * the decorations back inside the work area.  Other platforms, and hidden windows, return
         * GetPosition().
         *
         * @param aWindow window previously prepared by StabilizeWindowPosition()
         */
    wxPoint GetRestorablePosition( wxWindow* aWindow );

    /**
         * Intended to set the floating window level in macOS on a window
         */
    void SetFloatLevel( wxWindow* aWindow );

    /**
         * Release a modal window's parent-child relationship with its parent window.
         * This only has an effect on macOS, it is a NOP for GTK and MSW.
         *
         * On macOS, modal dialogs are attached as child windows using addChildWindow,
         * which causes them to disappear when dragged to a different monitor. This
         * function removes that child relationship and sets the window to a floating
         * level, allowing it to be freely moved across monitors while still staying
         * above other windows.
         */
    void ReleaseChildWindow( wxNonOwnedWindow* aWindow );

    /**
         * Configure a file dialog to show network and virtual file systems.
         *
         * On GTK, file dialogs default to showing only local files, which excludes
         * GVFS-mounted filesystems like Google Drive, SMB shares, SFTP connections,
         * and removable media mounted through GVFS. This function configures the
         * dialog to also show these non-local filesystems.
         *
         * This function must be called after creating the dialog but before calling
         * ShowModal().
         *
         * This is a NOP on Windows and macOS where network filesystems are shown by default.
         *
         * @param aDialog is the file dialog to configure
         */
    void AllowNetworkFileSystems( wxDialog* aDialog );

    /**
         * Display server types reported by GetNativeWindowHandles().
         */
    enum NATIVE_DISPLAY_TYPE
    {
        DISPLAY_UNKNOWN = 0,
        DISPLAY_X11 = 1,
        DISPLAY_WAYLAND = 2,
        DISPLAY_WIN32 = 3,
        DISPLAY_COCOA = 4,
    };

    /**
         * Cancel any pending scroll-to-item request on @p aCtrl.
         *
         * GtkTreeView keeps a "scroll_to_path" reference that survives across model
         * resets.  If the path becomes invalid (because the underlying rows were
         * rebuilt or removed) the next frame-clock tick crashes in
         * gtk_tree_view_get_row_height(NULL) from validate_visible_area.  Calling
         * this helper before a model reset replaces the queued row reference with
         * a column-only scroll request, which GtkTreeView frees on the way through
         * its deferred-scroll branch.  No-op on MSW and macOS where the native
         * controls do not exhibit this race.
         */
    void CancelPendingScroll( wxDataViewCtrl* aCtrl );

    /**
         * Bring the control's scroll position to the top once its model has been reset, as the rows it then shows are.
         *
         * GtkTreeView shows the rows of a reset model from the top but leaves the vertical adjustment of its scrolled
         * window (the scroll bar) at the offset the old rows had.  The two agree again only when something later
         * sets the adjustment, so what the tree shows is the top or the old offset by chance of what runs next, and
         * the scroll bar is out of step with the rows (#783).  This sets the adjustment from an idle callback, after
         * GtkTreeView has laid out the new rows; a scroll to a row asked for after the reset is applied later still.
         * No-op on MSW and macOS, whose native controls keep one scroll position.
         */
    void ResetScrollPosition( wxDataViewCtrl* aCtrl );

    /**
         * The width last asked of aColumn, by SetWidth or by the user dragging its border.
         *
         * wxGTK reports the width GTK last laid out, which lags a SetWidth until the next
         * layout, so reading it back right after setting it returns the old width.  The
         * generic control used on MSW also reports the stretch it gives its last column.
         */
    int GetColumnWidth( const wxDataViewColumn* aColumn );

    /**
         * Tag a top-level window with the freedesktop application id of its installed
         * launcher, setting the X11 WM_CLASS and, on Wayland, the surface application id.
         *
         * wxGTK derives the X11 res_class from the human-facing application display name and
         * only feeds the Wayland application id (from the class name) on wx >= 3.3.1.  Neither
         * matches the installed .desktop launcher, so a taskbar that groups by WM_CLASS
         * mis-associates the windows with an unrelated application (wrong icon, name, and
         * group).  Setting the id explicitly restores the association.  No-op on MSW and macOS,
         * where the application identity comes from the AppUserModelID / bundle identifier.
         *
         * May be called before the window is realized; the GTK backend defers applying the hint
         * to the realize/map signals, and also applies it immediately if already realized.
         *
         * @param aWindow is the top-level window to tag
         * @param aClass is the desktop application id, e.g. org.kicad.kicad
         */
    void SetWMClass( wxWindow* aWindow, const wxString& aClass );

    /**
         * Get the native handles needed to create a GPU surface for \a aWindow.
         *
         * @param aHandle [out] receives the X11 Window, wl_surface*, HWND or NSView*, or nullptr on failure.
         * @param aDisplay [out] receives the X11 Display* or wl_display*, otherwise nullptr.
         * @param aDisplayType [out] receives a NATIVE_DISPLAY_TYPE when not nullptr.
         */
    void GetNativeWindowHandles( wxWindow* aWindow, void** aHandle, void** aDisplay, int* aDisplayType = nullptr );

    /**
         * Prepare a realized widget for Vulkan or Metal rendering, before its first present.
         *
         * On GTK3/X11 this stops GTK's double-buffer blit from overwriting the GPU output. Other
         * platforms need nothing.
         */
    void PrepareForExternalRendering( wxWindow* aWindow );

    /**
         * Keep a child visible on top of a parent prepared with PrepareForExternalRendering().
         *
         * On GTK3/X11 a child is painted into its parent's window, where the next present overwrites it.
         * This makes the realized child's window native so the present is clipped around it.
         */
    void KeepAboveExternalRendering( wxWindow* aChild );

    /**
         * Make wx rebind \a aWindow to its native window every time the toolkit recreates it.
         *
         * Before wxWidgets 3.3.3, wxGTK only does this for a window created inside an unrealized
         * parent.  A window created inside a realized one, such as a wxNotebook page added after
         * the dialog is shown, loses its native window when it is reparented, and an EGL canvas
         * keeps presenting to the destroyed one.  Wayland and other platforms need nothing.
         */
    void RebindOnRealize( wxWindow* aWindow );

    /**
         * Call \a aHandler each time Command-period is pressed while \a aWindow's top-level window is the key
         * window, until RemoveCommandPeriodMonitor() is called with the handle returned.
         *
         * Command-period is the standard way to stop an operation on macOS, but it never arrives as a wxKeyEvent
         * there: AppKit takes the key press before any key-down reaches the window and sends the cancel: action
         * instead, and wxWidgets drops an action that does not come from a key-down it is handling (#494).  So the
         * key is caught on macOS by a local NSEvent monitor, which sees the key press before AppKit does anything with
         * it and leaves it to go on as it would have.  Other platforms have no such key and do nothing.
         *
         * @return a handle for RemoveCommandPeriodMonitor(), or nullptr where nothing was installed
         */
    void* AddCommandPeriodMonitor( wxWindow* aWindow, std::function<void()> aHandler );

    /**
         * Remove a monitor added by AddCommandPeriodMonitor().  A null handle is ignored.
         */
    void RemoveCommandPeriodMonitor( void* aMonitor );
} // namespace UI
} // namespace KIPLATFORM

#endif // KIPLATFORM_UI_H_
