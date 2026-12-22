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

#ifndef MENU_DEF_H
#define MENU_DEF_H

#include <functional>
#include <initializer_list>
#include <list>
#include <memory>
#include <string>
#include <vector>

// wxArrayString is a std::vector<wxString> exported from the wx DLL: without this, MSVC instantiates a second copy
#include <wx/arrstr.h>
#include <wx/string.h>

#include <tool/selection_conditions.h>

class ACTION_MENU;
class TOOL_MANAGER;
class CONDITIONAL_MENU;
class EDA_BASE_FRAME;
class EDA_DRAW_FRAME;
class TOOL_ACTION;
class TOOL_INTERACTIVE;
class WX_MENUBAR;
class wxMenuBar;
class wxMenuItem;


/**
 * One node of a declarative menu tree (Altium-style note, #menus-as-data).
 *
 * A node is a leaf (an action), a submenu (children), a separator, or a slot: a place where the frame puts what only
 * it can make at run time (the recent files, the language list). The tree holds no wx widgets, so the menu bar and
 * the key-sequence engine can both read it, and a test can walk it without a window.
 *
 * An entry's key (Key()) selects it while the menu is open, and is the second key of a sequence in the key-sequence
 * engine. Keys are unique within a menu. The key belongs to the entry, not to its label: a translation or a new
 * wording moves the label's `&` marker but never the key, and the menus show the label with the marker put on the
 * key's letter (MarkedLabel(), #937), or with " (&K)" after the text when the label lacks the letter. Every menu-bar
 * entry has a key, slots included (#975), but a generated one (Generated()); right-click menus carry none.
 */
struct MENU_DEF
{
    wxString              m_label;            ///< translated; an `&` in it marks a letter, Key() decides which
    wxUniChar             m_key = 0;          ///< the entry's key, any case; 0: none
    const TOOL_ACTION*    m_action = nullptr; ///< a leaf's action
    std::vector<MENU_DEF> m_children;         ///< a submenu's entries
    /// The selections the entry applies to (right-click menus): in a right-click menu an entry that does not apply is
    /// disabled in place, so every entry keeps its position (#932); the menu bar does not read it
    SELECTION_CONDITION m_appliesTo = SELECTION_CONDITIONS::ShowAlways;
    bool                m_isSeparator = false;
    bool                m_isCheck = false; ///< a leaf shown with a check mark
    std::string         m_slot;            ///< a slot's name: the frame fills it in when the menu is built

    /// An entry that exists for key sequences only: the menu builders leave it out, and the key-sequence engine reads
    /// it like any other (a second way to type an action, or a popup that has no place in the menu bar).
    bool m_isKeyOnly = false;

    /// An entry made from data at run time (one per constraint action, say, or a slot that is a list), whose label the
    /// tree does not choose: it takes no key, and EntriesWithoutKey() leaves it out.
    bool m_isGenerated = false;

    /// The action the key-sequence engine runs for this leaf when it differs from the menu's (a menu has no cursor, so
    /// its zoom is about the window center, and the key sequence's is about the cursor). Null: m_action.
    const TOOL_ACTION* m_keyAction = nullptr;

    /// A caption worked out each time the menu is built or opened, from the state of the editor (counts in a label,
    /// "Shelve 8 Polygon(s)"). Empty: m_label. It is shown marked like the label (MarkedLabel()); Key() is the key.
    std::function<wxString( TOOL_MANAGER* )> m_caption;

    /// Whether the leaf can be chosen, worked out with the caption. Empty: always.
    std::function<bool( TOOL_MANAGER* )> m_isEnabled;

    /// Empty for an entry that is always there. Otherwise it is asked when the menu is built, and a false answer leaves
    /// the entry out (an advanced setting that is off, a program that runs on its own). The tree still holds it.
    std::function<bool()> m_isAvailable;

    /// A leaf that runs \a aAction.
    static MENU_DEF Item( const wxString& aLabel, const TOOL_ACTION& aAction );

    /// A leaf that runs \a aAction, selected by \a aKey.
    static MENU_DEF Item( wxUniChar aKey, const wxString& aLabel, const TOOL_ACTION& aAction );

    /// A leaf that runs \a aAction and is shown with a check mark.
    static MENU_DEF CheckItem( const wxString& aLabel, const TOOL_ACTION& aAction );

    /// A leaf that runs \a aAction, is shown with a check mark and is selected by \a aKey.
    static MENU_DEF CheckItem( wxUniChar aKey, const wxString& aLabel, const TOOL_ACTION& aAction );

    /// A leaf that applies only while \a aCondition holds (disabled in place otherwise, in a right-click menu).
    static MENU_DEF Item( const wxString& aLabel, const TOOL_ACTION& aAction, const SELECTION_CONDITION& aCondition );

    /// A submenu of \a aChildren.
    static MENU_DEF Submenu( const wxString& aLabel, std::initializer_list<MENU_DEF> aChildren );

    /// A submenu of \a aChildren, opened by \a aKey.
    static MENU_DEF Submenu( wxUniChar aKey, const wxString& aLabel, std::initializer_list<MENU_DEF> aChildren );

    /// A submenu that applies only while \a aCondition holds (disabled in place otherwise, in a right-click menu).
    static MENU_DEF Submenu( const wxString& aLabel, const SELECTION_CONDITION& aCondition,
                             std::initializer_list<MENU_DEF> aChildren );

    static MENU_DEF Separator();

    /// A named place the frame fills in. \a aLabel is the title of the submenu a frame may put there.
    static MENU_DEF Slot( const wxString& aLabel, const std::string& aSlot );

    /// A slot with a key: typing it does what choosing the item the frame put there does, or opens the submenu, or the
    /// items when there are several (#975). BuildActionMenu() marks the key on a slot's one item, whatever its label.
    static MENU_DEF Slot( wxUniChar aKey, const wxString& aLabel, const std::string& aSlot );

    /// A copy of this node that is built only when \a aPredicate answers true.
    MENU_DEF When( const std::function<bool()>& aPredicate ) const;

    /// A copy of this leaf with a caption and, optionally, an enabled state that follow the state of the editor.
    MENU_DEF WithCaption( const std::function<wxString( TOOL_MANAGER* )>& aCaption,
                          const std::function<bool( TOOL_MANAGER* )>&     aIsEnabled = nullptr ) const;

    /// A copy of this node that only the key-sequence engine sees: no menu is built for it.
    MENU_DEF KeyOnly() const;

    /// A copy of this node marked as made from data at run time (m_isGenerated).
    MENU_DEF Generated() const;

    /**
     * On macOS wxWidgets moves a Preferences item into the application menu, so the one at the end of an editor's Tools
     * menu, and the separator before it, are kept out of the menus there. False on macOS, true elsewhere: the condition
     * of that separator (When()).
     */
    static bool IsNotMacOS();

    /// A copy of this node that is key-only on macOS (KeyOnly()) and unchanged elsewhere: that Preferences item, whose
    /// keys work on every platform
    MENU_DEF KeyOnlyOnMacOS() const;

    /// A copy of this leaf whose key sequence runs \a aAction, where its menu entry runs the action it was made with.
    MENU_DEF ByKey( const TOOL_ACTION& aAction ) const;

    /// A copy of \a aNode in which every entry that has a key shows it in the right-hand column (`Label\tP`), for a
    /// popup that has no mnemonics of its own (macOS).
    static MENU_DEF WithLetterHints( const MENU_DEF& aNode );

    /// The action a key sequence reaching this leaf runs.
    const TOOL_ACTION* KeyAction() const { return m_keyAction ? m_keyAction : m_action; }

    bool IsAvailable() const { return !m_isAvailable || m_isAvailable(); }
    bool IsSeparator() const { return m_isSeparator; }
    bool IsSubmenu() const { return !m_isSeparator && !m_action && m_slot.empty(); }
    bool IsSlot() const { return !m_slot.empty(); }
    bool IsAction() const { return m_action != nullptr; }

    /**
     * The letter the label marks, upper case: the letter after the first `&` that is not part of `&&`.
     *
     * @return 0 when the label has none.
     */
    wxUniChar Mnemonic() const;

    /**
     * The entry's key, upper case: what selects it in its menu and in a key sequence (m_key). The label's marker
     * (Mnemonic()) has no say.
     *
     * @return 0 for an entry that has no key.
     */
    wxUniChar Key() const;

    /**
     * \a aShown (the label, or a caption) marked for \a aKey, as a menu shows it. Only the text before a tab is
     * touched; the rest is the menu's right-hand column. An `&` already on a letter that is \a aKey in either case is
     * kept. Otherwise every single `&` is taken out (`&&`, a literal ampersand, stays) and the marker goes before the
     * first letter that is \a aKey and starts a word, else before the first that is \a aKey anywhere, else the text
     * gets " (&K)" after it, as translations do for a key their wording lacks. With no key the markers are taken out.
     */
    static wxString MarkLabel( const wxString& aShown, wxUniChar aKey );

    /// \a aShown marked for this entry's key (MarkLabel()).
    wxString MarkedLabel( const wxString& aShown ) const { return MarkLabel( aShown, Key() ); }

    /// Visit every node, parents before children, with the labels of the submenus above it, outermost first.
    void Walk( const std::function<void( const MENU_DEF& aNode, const std::vector<wxString>& aPath )>& aVisitor ) const;

    /// Every action in the tree, in menu order. An action in two places is listed twice.
    std::vector<const TOOL_ACTION*> Actions() const;

    /// Whether the tree has an entry for \a aAction, as a menu entry or as the action a key sequence runs.
    bool Contains( const TOOL_ACTION& aAction ) const;

    /// Every slot name in the tree.
    std::vector<std::string> Slots() const;

    /**
     * One message for each pair of entries that share a key within a menu, at every level.
     *
     * The message names the menu and both entries. A menu bar's top-level entries are one menu.
     */
    std::vector<wxString> DuplicateKeys() const;

    /// One message for each entry that is not a separator or generated (m_isGenerated) and has no key.
    std::vector<wxString> EntriesWithoutKey() const;

    /**
     * One message for each entry whose label a menu would show changed (MarkedLabel()): its `&` is on a letter other
     * than its key, its key's letter is in it unmarked, or it has no key and marks a letter. A label that marks nothing
     * and lacks its key's letter passes: it is shown with " (&K)" after it (Cross Select Mode). Any other label that
     * passes is shown as written; a translation that fails is still shown with the key marked.
     */
    std::vector<wxString> LabelsMarkTheirKeys() const;

    /**
     * One message for each leaf whose action is null, has no name, or is not in \a aRegistered, and for each empty
     * submenu. A message names the action.
     */
    std::vector<wxString> UnresolvedActions( const std::list<TOOL_ACTION*>& aRegistered ) const;
};


/// A tree entry left out on purpose, so a test can tell a decision from a loss.
struct MENU_OMISSION
{
    const char* m_sequence;   ///< the Altium-style note's key sequence, or what the entry is
    const char* m_actionName; ///< the registered name of an action that exists but has no entry, else nullptr
    const char* m_reason;
};


/**
 * Fills a slot: adds what the frame makes at run time to \a aParent, in the place the slot has in the tree.
 *
 * It may add nothing, as a slot whose entry exists only under a project manager does. @return true when the slot is
 * one it fills, whether or not it added anything; false for a slot it does not know, which BuildActionMenu() reports
 * (#838). An editor's filler ends with FillCommonMenuSlot() for the slots every editor has.
 */
using MENU_SLOT_FILLER = std::function<bool( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )>;


/// The menu bar slots every editor has, filled by FillCommonMenuSlot(); an editor's slot names alias these
namespace COMMON_MENU_SLOT
{
constexpr const char* PLUGINS = "plugins";
constexpr const char* LANGUAGES = "languages";
} // namespace COMMON_MENU_SLOT


/**
 * Fill \a aSlot if it is one of the COMMON_MENU_SLOT a frame without a canvas has: the language list. This is the form
 * for a frame that is not an EDA_DRAW_FRAME, such as the simulator or the project manager (#901). @return false for
 * any other slot, External Plugins included, adding nothing.
 */
bool FillCommonMenuSlot( EDA_BASE_FRAME& aFrame, TOOL_INTERACTIVE* aTool, const std::string& aSlot,
                         const MENU_DEF& aNode, ACTION_MENU& aParent );

/**
 * Fill \a aSlot if it is one of COMMON_MENU_SLOT: External Plugins, with the API plugins of \a aFrame when the API
 * server is on, or what the form for any frame fills. @return false for any other slot, adding nothing.
 */
bool FillCommonMenuSlot( EDA_DRAW_FRAME& aFrame, TOOL_INTERACTIVE* aTool, const std::string& aSlot,
                         const MENU_DEF& aNode, ACTION_MENU& aParent );


/**
 * Gives a slot of a conditional menu its submenu: a menu that already exists, such as a tool's own, which the slot
 * shows under the slot's condition. The menu is not owned by the conditional menu. Null leaves the slot empty.
 */
using CONDITIONAL_SLOT_FILLER = std::function<ACTION_MENU*( const MENU_DEF& aSlot )>;


/**
 * Build the menu for a submenu node: its label is the title, its children the entries. Conditions are ignored, because
 * a menu bar has no selection to test (BuildConditionalMenu() keeps them). A slot that \a aFillSlot does not fill
 * adds nothing and fails a wx assertion (#838). The caller owns the menu.
 */
ACTION_MENU* BuildActionMenu( const MENU_DEF& aSubmenu, TOOL_INTERACTIVE* aTool,
                              const MENU_SLOT_FILLER& aFillSlot = MENU_SLOT_FILLER() );

/**
 * Build a menu whose entries come and go with the selection, for a submenu node: each node's condition is the
 * entry's condition (CONDITIONAL_MENU::Evaluate() applies them). Its entries carry their actions' own labels, as a
 * CONDITIONAL_MENU's always do, and its submenus the labels of the tree. A slot is shown as the submenu \a aFillSlot
 * gives it, if there is a filler. The caller owns the menu.
 */
CONDITIONAL_MENU* BuildConditionalMenu( const MENU_DEF& aSubmenu, TOOL_INTERACTIVE* aTool,
                                        const CONDITIONAL_SLOT_FILLER& aFillSlot = CONDITIONAL_SLOT_FILLER() );

/**
 * The submenu among \a aSubMenus that fills the slot \a aSlot: the one whose slot name (ACTION_MENU::SetSlotName())
 * is the slot's own name, never its title, which a translation or a new wording can change (#808). Each title is
 * brought up to date on the way, as before a menu is shown. @return null, failing in a debug build, when there is none.
 */
ACTION_MENU* FindSlotSubMenu( const std::vector<std::shared_ptr<ACTION_MENU>>& aSubMenus, const MENU_DEF& aSlot );

/**
 * Build a frame's menu bar: each child of \a aBar is a menu, titled with its label. The frame appends its help menu.
 * The caller owns the bar and gives it to the frame.
 */
WX_MENUBAR* BuildMenuBar( const MENU_DEF& aBar, TOOL_INTERACTIVE* aTool,
                          const MENU_SLOT_FILLER& aFillSlot = MENU_SLOT_FILLER() );

/**
 * The items that fill the slot \a aSlot in \a aMenuBar, as BuildActionMenu() recorded them, separators left out: the
 * live items, with the state and the submenus they have now. Empty when the frame put nothing there (a slot of another
 * platform, or one that depends on a setting) or no menu of the bar has the slot.
 */
std::vector<wxMenuItem*> FindSlotItems( const wxMenuBar& aMenuBar, const std::string& aSlot );

#endif // MENU_DEF_H
