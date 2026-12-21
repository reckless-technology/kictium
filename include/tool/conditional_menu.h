/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2015 CERN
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

#ifndef CONDITIONAL_MENU_H
#define CONDITIONAL_MENU_H

#include <tool/selection_conditions.h>
#include <tool/action_menu.h>
#include <list>
#include <set>

class PCB_SELECTION_TOOL;
class TOOL_ACTION;
class TOOL_INTERACTIVE;

enum class BITMAPS : unsigned int;


/**
 * Kictium (#932): what a false condition does to an entry. KiCad's own menus hide it (the default); a right-click
 * menu built from a menu tree disables it in place, so every entry keeps its position.
 */
enum class CONDITION_EFFECT
{
    HIDE,
    DISABLE,

    /// A submenu that is disabled is shown as a plain disabled item with its title: its contents are not added, so
    /// its update(), which may read and change the selection (Unfold from Bus), never runs for a selection it does not
    /// apply to
    DISABLE_AS_PLACEHOLDER
};


class CONDITIONAL_MENU : public ACTION_MENU
{
public:
    /// Constant to indicate that we do not care about an #ENTRY location in the menu.
    static const int ANY_ORDER = -1;

    CONDITIONAL_MENU( TOOL_INTERACTIVE* aTool );

    ACTION_MENU* create() const override;

    /**
     * Add a menu entry to run a #TOOL_ACTION on selected items.
     *
     * @param aAction is a menu entry to be added.
     * @param aCondition is a condition that has to be fulfilled to show the menu entry in the menu.
     * @param aOrder determines location of the added item, higher numbers are put on the bottom.
     *               You may use ANY_ORDER here if you think it does not matter.
     */
    void AddItem( const TOOL_ACTION& aAction, const SELECTION_CONDITION& aCondition, int aOrder = ANY_ORDER,
                  CONDITION_EFFECT aEffect = CONDITION_EFFECT::HIDE );

    void AddItem( int aId, const wxString& aText, const wxString& aTooltip, BITMAPS aIcon,
                  const SELECTION_CONDITION& aCondition, int aOrder = ANY_ORDER );

    /**
     * Add a checked menu entry to run a TOOL_ACTION on selected items.
     *
     * The condition for checking the menu entry should be supplied through a #ACTION_CONDITIONS
     * registered with the #ACTION_MANAGER.
     *
     * @param aAction is a menu entry to be added.
     * @param aCondition is a condition that has to be fulfilled to show the menu entry in the menu.
     * @param aOrder determines location of the added item, higher numbers are put on the bottom.
     *               You may use #ANY_ORDER here if you think it does not matter.
     */
    void AddCheckItem( const TOOL_ACTION& aAction, const SELECTION_CONDITION& aCondition, int aOrder = ANY_ORDER,
                       CONDITION_EFFECT aEffect = CONDITION_EFFECT::HIDE );

    void AddCheckItem( int aId, const wxString& aText, const wxString& aTooltip, BITMAPS aIcon,
                       const SELECTION_CONDITION& aCondition, int aOrder = ANY_ORDER );

    /**
     * Add a submenu to the menu.
     * #CONDITIONAL_MENU takes ownership of the added menu, so it will be freed when the
     * #CONDITIONAL_MENU object is destroyed.
     *
     * @param aMenu is the submenu to be added.
     * @param aCondition is a condition that has to be fulfilled to show the submenu entry in
     *                   the menu.
     * @param aOrder determines location of the added menu, higher numbers are put on the bottom.
     *               You may use ANY_ORDER here if you think it does not matter.
     */
    void AddMenu( ACTION_MENU* aMenu, const SELECTION_CONDITION& aCondition = SELECTION_CONDITIONS::ShowAlways,
                  int aOrder = ANY_ORDER, CONDITION_EFFECT aEffect = CONDITION_EFFECT::HIDE );

    /**
     * Add a separator to the menu.
     *
     * @param aOrder determines location of the separator, higher numbers are put on the bottom.
     */
    void AddSeparator( int aOrder = ANY_ORDER );

    void AddSeparator( const SELECTION_CONDITION& aCondition, int aOrder = ANY_ORDER );

    /**
     * Update the contents of the menu based on the supplied conditions.
     */
    void Evaluate( const SELECTION& aSelection );

    /// Kictium (#932): the last Evaluate() disabled the item \a aId in place, because its condition was false
    bool IsDisabledInPlace( int aId ) const { return m_disabledInPlace.count( aId ) > 0; }

    /**
     * Update the initial contents so that wxWidgets doesn't get its knickers tied in a knot
     * over the menu being empty (mainly an issue on GTK, but also on OSX with the preferences
     * and quit menu items).
     */
    void Resolve();

private:
    /// Helper class to organize menu entries.
    class ENTRY
    {
    public:
        ENTRY( const TOOL_ACTION* aAction, SELECTION_CONDITION aCondition, int aOrder, bool aCheckmark,
               CONDITION_EFFECT aEffect = CONDITION_EFFECT::HIDE ) :
                m_type( ACTION ),
                m_icon( static_cast<BITMAPS>( 0 ) ),
                m_condition( std::move( aCondition ) ),
                m_order( aOrder ),
                m_isCheckmarkEntry( aCheckmark ),
                m_effect( aEffect )
        {
            m_data.action = aAction;
        }

        ENTRY( ACTION_MENU* aMenu, SELECTION_CONDITION aCondition, int aOrder,
               CONDITION_EFFECT aEffect = CONDITION_EFFECT::HIDE ) :
                m_type( MENU ),
                m_icon( static_cast<BITMAPS>( 0 ) ),
                m_condition( std::move( aCondition ) ),
                m_order( aOrder ),
                m_isCheckmarkEntry( false ),
                m_effect( aEffect )
        {
            m_data.menu = aMenu;
        }

        ENTRY( const wxMenuItem& aItem, BITMAPS aBitmap, SELECTION_CONDITION aCondition, int aOrder, bool aCheckmark ) :
                m_type( WXITEM ),
                m_icon( aBitmap ),
                m_condition( std::move( aCondition ) ),
                m_order( aOrder ),
                m_isCheckmarkEntry( aCheckmark )
        {
            m_data.wxItem =
                    new wxMenuItem( nullptr, aItem.GetId(), aItem.GetItemLabel(), aItem.GetHelp(), aItem.GetKind() );
        }

        // Separator
        ENTRY( SELECTION_CONDITION aCondition, int aOrder ) :
                m_type( SEPARATOR ),
                m_icon( static_cast<BITMAPS>( 0 ) ),
                m_data(),
                m_condition( std::move( aCondition ) ),
                m_order( aOrder ),
                m_isCheckmarkEntry( false )
        {
        }

        ENTRY( const ENTRY& aEntry );

        ~ENTRY();

        /// Possible entry types.
        enum ENTRY_TYPE
        {
            ACTION,
            MENU,
            WXITEM,
            SEPARATOR
        };

        inline ENTRY_TYPE Type() const { return m_type; }

        inline BITMAPS GetIcon() const { return m_icon; }

        inline const TOOL_ACTION* Action() const
        {
            assert( m_type == ACTION );
            return m_data.action;
        }

        inline ACTION_MENU* Menu() const
        {
            assert( m_type == MENU );
            return m_data.menu;
        }

        inline wxMenuItem* wxItem() const
        {
            assert( m_type == WXITEM );
            return m_data.wxItem;
        }

        inline bool IsCheckmarkEntry() const { return m_isCheckmarkEntry; }

        inline const SELECTION_CONDITION& Condition() const { return m_condition; }

        inline int Order() const { return m_order; }

        inline CONDITION_EFFECT Effect() const { return m_effect; }

        inline void SetOrder( int aOrder ) { m_order = aOrder; }

    private:
        ENTRY_TYPE m_type;
        BITMAPS    m_icon;

        // This class owns the wxItem object and needs to create, copy and delete it accordingly
        // But it does not own the action nor menu item
        union
        {
            const TOOL_ACTION* action;
            ACTION_MENU*       menu;
            wxMenuItem*        wxItem;
        } m_data;

        /// Condition to be fulfilled to show the entry in menu.
        SELECTION_CONDITION m_condition;

        /// Order number, the higher the number the lower position it takes it is in the menu.
        int m_order;

        bool m_isCheckmarkEntry;

        /// Kictium (#932): what a false condition does: hide the entry, or disable it in place
        CONDITION_EFFECT m_effect = CONDITION_EFFECT::HIDE;
    };

    /// Inserts the entry, preserving the requested order.
    void addEntry( ENTRY aEntry );

    /// List of all menu entries.
    std::list<ENTRY> m_entries;

    /// Kictium (#932): the items the last Evaluate() disabled in place, kept disabled by the frame's update-UI handler
    std::set<int> m_disabledInPlace;
};


/**
 * Kictium (#932): the update-UI event of the item \a aId comes from a right-click menu that disabled the item in place
 * (\a aEventObject is the menu whose item it is: wxMenuBase::UpdateUI sets it, a submenu's own for its items), so the
 * item stays disabled whatever its action's registered conditions say.
 */
bool KeepDisabledInPlace( const wxObject* aEventObject, int aId );

#endif /* CONDITIONAL_MENU_H */
