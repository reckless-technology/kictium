/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013-2017 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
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

#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>
#include <list>
#include <functional>

#include <wx/menu.h>
#include <tool/tool_event.h>

class KIFACE_BASE;
class TOOL_INTERACTIVE;
class TOOL_MANAGER;

enum class BITMAPS : unsigned int;

/**
 * Define the structure of a menu based on ACTIONs.
 */
class ACTION_MENU : public wxMenu
{
public:
    /// Default constructor
    ACTION_MENU( bool isContextMenu, TOOL_INTERACTIVE* aTool = nullptr );

    ~ACTION_MENU() override;

    ACTION_MENU( const ACTION_MENU& aMenu ) = delete;
    ACTION_MENU& operator=( const ACTION_MENU& aMenu ) = delete;

    /**
     * Set title for the menu. The title is shown as a text label shown on the top of
     * the menu.
     *
     * @param aTitle is the new title.
     */
    void SetTitle( const wxString& aTitle ) override;
    void SetUntranslatedTitle( const wxString& aTitle ) { m_untranslatedTitle = aTitle; }

    // Yes, it hides a non-virtual method in the parent class.
    wxString GetTitle() const { return m_title; }

    /// The untranslated name of the right-click menu slot this menu fills (PCB_CONTEXT_SLOT, SCH_CONTEXT_SLOT), by
    /// which FindSlotSubMenu() finds it whatever its title reads; empty for a menu that no slot shows
    void               SetSlotName( const std::string& aName ) { m_slotName = aName; }
    const std::string& GetSlotName() const { return m_slotName; }

    /// The items a frame put in this menu for the menu-bar slot \a aSlot (BuildActionMenu()), by which a key sequence
    /// finds them (FindSlotItems()). A clone does not carry them.
    void SetSlotItems( const std::string& aSlot, const std::vector<wxMenuItem*>& aItems )
    {
        m_slotItems[aSlot] = aItems;
    }

    /// The items of the slot \a aSlot; empty for one that is empty or not in this menu.
    std::vector<wxMenuItem*> GetSlotItems( const std::string& aSlot ) const;

    /// Append a copy of each of \a aItems, items of another ACTION_MENU, which do here what they do there.
    void AppendCopiesOf( const std::vector<wxMenuItem*>& aItems );

    /**
     * Decide whether a title for a pop up menu should be displayed.
     */
    void DisplayTitle( bool aDisplay = true );

    /**
     * Assign an icon for the entry.
     *
     * @param aIcon is the icon to be assigned. NULL is used to remove icon.
     */
    void SetIcon( BITMAPS aIcon );

    /**
     * Add a wxWidgets-style entry to the menu.
     *
     * After highlighting/selecting the entry, a wxWidgets event is generated.
     */
    wxMenuItem* Add( const wxString& aLabel, int aId, BITMAPS aIcon );
    wxMenuItem* Add( const wxString& aLabel, const wxString& aToolTip, int aId, BITMAPS aIcon,
                     bool aIsCheckmarkEntry = false );

    /**
     * Add an entry to the menu based on the #TOOL_ACTION object.
     *
     * After selecting the entry, a #TOOL_EVENT command containing name of the action is sent.
     *
     * @param aAction is the action to be added to menu entry.
     * @param aIsCheckmarkEntry is true to indicate a check menu entry, false for normal menu entry
     * @param aOverrideLabel is the label to show in the menu (overriding the action's menu text)
     *        when non-empty
     * @param aKeyAction is the action whose key the entry shows, when that is not aAction (a declarative menu's
     *        ByKey()): Zoom In runs zoomInCenter and shows the key of zoomIn. Such a key is shown as text only, where
     *        it would be text anyway (a bare key on macOS), and never made the entry's native accelerator, which would
     *        run aAction instead.
     */
    wxMenuItem* Add( const TOOL_ACTION& aAction, bool aIsCheckmarkEntry = false,
                     const wxString& aOverrideLabel = wxEmptyString, const TOOL_ACTION* aKeyAction = nullptr );

    /**
     * Add an action menu as a submenu.
     *
     * The difference between this function and wxMenu::AppendSubMenu() is the capability to
     * handle icons.
     *
     * @param aMenu is the submenu to be added. This should be a new instance (use Clone()) if
     *        required as the menu is destructed after use.
     */
    wxMenuItem* Add( ACTION_MENU* aMenu );

    /**
     * Add a standard close item to the menu with the accelerator key CTRL-W.
     *
     * Emits the wxID_CLOSE event.
     *
     * @param aAppname is the application name to append to the tooltip.
     */
    void AddClose( const wxString& aAppname = "" );

    /**
     * Add either a standard Quit or Close item to the menu.
     *
     * If \a aKiface is NULL or in single-instance then quit (wxID_EXIT) is used, otherwise
     * close (wxID_CLOSE) is used.
     *
     * @param aKiface is the face to close.
     * @param aAppname is the application name to append to the tooltip.
     * @param aIsCtrlQQuit is true only in the project manager. In every editor Ctrl+Q shows the Selection Memory panel
     *        and Ctrl+Shift+Q quits.
     */
    void AddQuitOrClose( KIFACE_BASE* aKiface, wxString aAppname = "", bool aIsCtrlQQuit = false );

    /**
     * Add a standard Quit item to the menu.
     *
     * Emits the wxID_EXIT event.
     *
     * @param aAppname is the application name to append to the tooltip.
     */
    void AddQuit( const wxString& aAppname = "" );

    /**
     * Remove all the entries from the menu (as well as its title).
     *
     * It leaves the menu in the initial state.
     */
    void Clear();

    /**
     * Return true if the menu has any enabled items.
     */
    bool HasEnabledItems() const;

    /**
     * Return the position of selected item.
     *
     * If the returned value is negative, that means that menu was dismissed.
     *
     * @return The position of selected item in the action menu.
     */
    inline int GetSelected() const { return m_selected; }

    /**
     * Run update handlers for the menu and its submenus.
     */
    void UpdateAll();

    /**
     * Make the entry \a aId follow the state of the editor: its caption and whether it can be chosen are worked out
     * again each time the menu is opened (and now).
     */
    void SetDynamicItem( int aId, const std::function<wxString( TOOL_MANAGER* )>& aCaption,
                         const std::function<bool( TOOL_MANAGER* )>& aIsEnabled );

    /// One entry of the list a menu builds again each time it opens (SetDynamicList).
    struct DYNAMIC_LIST_ENTRY
    {
        wxString m_caption;
        bool     m_isChecked = false;
    };

    /**
     * End the menu with a list of check entries worked out again each time it opens (and now), such as the symbol
     * editor's modes: at most \a aMaxCount of them, with the IDs from \a aFirstId on. Choosing entry \a n sends the
     * event \a aChoose returns for it.
     */
    void SetDynamicList( int aFirstId, int aMaxCount,
                         const std::function<std::vector<DYNAMIC_LIST_ENTRY>( TOOL_MANAGER* )>& aEntries,
                         const std::function<OPT_TOOL_EVENT( int aIndex )>&                     aChoose );

    /**
     * Used by some menus to just-in-time translate their titles.
     */
    virtual void UpdateTitle()
    {
        if( !m_untranslatedTitle.IsEmpty() )
            m_title = wxGetTranslation( m_untranslatedTitle );
    }

    /**
     * Clear the dirty flag on the menu and all descendants.
     */
    void ClearDirty();
    void SetDirty();

    /**
     * Set a tool that is the creator of the menu.
     *
     * @param aTool is the tool that created the menu.
     */
    void SetTool( TOOL_INTERACTIVE* aTool );

    /**
     * Create a deep, recursive copy of this ACTION_MENU.
     */
    ACTION_MENU* Clone() const;

    void OnMenuEvent( wxMenuEvent& aEvent );
    void OnIdle( wxIdleEvent& event );

    virtual bool PassHelpTextToHandler() { return false; }

    static constexpr bool NORMAL = false;
    static constexpr bool CHECK = true;

protected:
    /// Return an instance of this class. It has to be overridden in inheriting classes.
    virtual ACTION_MENU* create() const;

    /// Return an instance of TOOL_MANAGER class.
    TOOL_MANAGER* getToolManager() const;

    /**
     * Update menu state stub.
     *
     * It is called before a menu is shown, in order to update its state.  Here you can tick
     * current settings, enable/disable entries, etc.
     */
    virtual void update() {}

    /**
     * Event handler stub.
     *
     * It should be used if you want to generate a #TOOL_EVENT from a wxMenuEvent.  It will be
     * called when a menu entry is clicked.
     */
    virtual OPT_TOOL_EVENT eventHandler( const wxMenuEvent& ) { return OPT_TOOL_EVENT(); }

    /**
     * Copy another menus data to this instance.
     *
     * Old entries are preserved and ones form aMenu are copied.
     */
    void copyFrom( const ACTION_MENU& aMenu );

protected:
    /**
     * Append a copy of wxMenuItem.
     */
    wxMenuItem* appendCopy( const wxMenuItem* aSource );

    /// Initialize handlers for events.
    void setupEvents();

    /// Update hot key settings for TOOL_ACTIONs in this menu.
    void updateHotKeys();

    /// Traverse the submenus tree looking for a submenu capable of handling a particular menu
    /// event. In case it is handled, it is returned the aToolEvent parameter.
    void runEventHandlers( const wxMenuEvent& aMenuEvent, OPT_TOOL_EVENT& aToolEvent );

    /// Run a function on the menu and all its submenus.
    void runOnSubmenus( std::function<void( ACTION_MENU* )> aFunction );

    /// Check if any of submenus contains a TOOL_ACTION with a specific ID.
    OPT_TOOL_EVENT findToolAction( int aId );

    bool    m_isForcedPosition;
    wxPoint m_forcedPosition;

    bool m_dirty; // Menu requires update before display

    bool m_titleDisplayed;
    bool m_isContextMenu;

    /// Menu title.
    wxString m_title;
    wxString m_untranslatedTitle;

    /// The slot this menu fills, untranslated; see SetSlotName()
    std::string m_slotName;

    /// The items that fill each menu-bar slot of this menu, by slot name; see SetSlotItems(). Non-owning.
    std::map<std::string, std::vector<wxMenuItem*>> m_slotItems;

    /// Optional icon.
    BITMAPS m_icon;

    /// Store the id number of selected item.
    int m_selected;

    /// Creator of the menu.
    TOOL_INTERACTIVE* m_tool;

    /// Associates tool actions with menu item IDs. Non-owning.
    std::map<int, const TOOL_ACTION*> m_toolActions;

    /// The label each item had before a key was added to it as text (macOS, see updateHotKeys()), by item ID.
    std::map<int, wxString> m_plainLabels;

    /// The action whose key an item shows, where that is not the item's own action (see Add()), by item ID. Non-owning.
    std::map<int, const TOOL_ACTION*> m_keyActions;

    struct DYNAMIC_ITEM
    {
        std::function<wxString( TOOL_MANAGER* )> m_caption;
        std::function<bool( TOOL_MANAGER* )>     m_isEnabled;
    };

    /// The entries whose caption follows the editor, by item ID.
    std::map<int, DYNAMIC_ITEM> m_dynamicItems;

    /// Work out the captions and enabled states of m_dynamicItems, and the entries of m_dynamicList.
    void refreshDynamicItems();

    struct DYNAMIC_LIST
    {
        int                                                             m_firstId = 0;
        int                                                             m_maxCount = 0;
        std::function<std::vector<DYNAMIC_LIST_ENTRY>( TOOL_MANAGER* )> m_entries;
        std::function<OPT_TOOL_EVENT( int aIndex )>                     m_choose;
    };

    /// The list at the end of the menu that is built again each time it opens (SetDynamicList).
    std::optional<DYNAMIC_LIST> m_dynamicList;

    /// The event for the dynamic list entry \a aId, in this menu or one of its submenus; none when it is not one.
    OPT_TOOL_EVENT dynamicListEvent( int aId );

    /**
     * Build m_dynamicList's entries again, in this menu and its submenus. A list whose captions are as shown keeps its
     * entries, only their check marks moved, so a menu already sized is not resized.
     */
    void refreshDynamicLists();

    /// List of submenus.
    std::list<ACTION_MENU*> m_submenus;

    friend class TOOL_INTERACTIVE;
};
