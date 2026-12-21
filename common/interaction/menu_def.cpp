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

#include <menu_def.h>

#include <algorithm>
#include <map>

#include <tool/tool_action.h>
#include <wx/wxcrt.h>


MENU_DEF MENU_DEF::Item( const wxString& aLabel, const TOOL_ACTION& aAction )
{
    MENU_DEF def;
    def.m_label = aLabel;
    def.m_action = &aAction;
    return def;
}


MENU_DEF MENU_DEF::Item( wxUniChar aKey, const wxString& aLabel, const TOOL_ACTION& aAction )
{
    MENU_DEF def = Item( aLabel, aAction );
    def.m_key = aKey;
    return def;
}


MENU_DEF MENU_DEF::CheckItem( const wxString& aLabel, const TOOL_ACTION& aAction )
{
    MENU_DEF def = Item( aLabel, aAction );
    def.m_isCheck = true;
    return def;
}


MENU_DEF MENU_DEF::CheckItem( wxUniChar aKey, const wxString& aLabel, const TOOL_ACTION& aAction )
{
    MENU_DEF def = CheckItem( aLabel, aAction );
    def.m_key = aKey;
    return def;
}


MENU_DEF MENU_DEF::Item( const wxString& aLabel, const TOOL_ACTION& aAction, const SELECTION_CONDITION& aCondition )
{
    MENU_DEF def = Item( aLabel, aAction );
    def.m_appliesTo = aCondition;
    return def;
}


MENU_DEF MENU_DEF::Submenu( const wxString& aLabel, std::initializer_list<MENU_DEF> aChildren )
{
    MENU_DEF def;
    def.m_label = aLabel;
    def.m_children.assign( aChildren.begin(), aChildren.end() );
    return def;
}


MENU_DEF MENU_DEF::Submenu( wxUniChar aKey, const wxString& aLabel, std::initializer_list<MENU_DEF> aChildren )
{
    MENU_DEF def = Submenu( aLabel, aChildren );
    def.m_key = aKey;
    return def;
}


MENU_DEF MENU_DEF::Submenu( const wxString& aLabel, const SELECTION_CONDITION& aCondition,
                            std::initializer_list<MENU_DEF> aChildren )
{
    MENU_DEF def = Submenu( aLabel, aChildren );
    def.m_appliesTo = aCondition;
    return def;
}


MENU_DEF MENU_DEF::Separator()
{
    MENU_DEF def;
    def.m_isSeparator = true;
    return def;
}


MENU_DEF MENU_DEF::Slot( const wxString& aLabel, const std::string& aSlot )
{
    MENU_DEF def;
    def.m_label = aLabel;
    def.m_slot = aSlot;
    return def;
}


MENU_DEF MENU_DEF::Slot( wxUniChar aKey, const wxString& aLabel, const std::string& aSlot )
{
    MENU_DEF def = Slot( aLabel, aSlot );
    def.m_key = aKey;
    return def;
}


MENU_DEF MENU_DEF::When( const std::function<bool()>& aPredicate ) const
{
    MENU_DEF def = *this;
    def.m_isAvailable = aPredicate;
    return def;
}


MENU_DEF MENU_DEF::KeyOnly() const
{
    MENU_DEF def = *this;
    def.m_isKeyOnly = true;
    return def;
}


MENU_DEF MENU_DEF::Generated() const
{
    MENU_DEF def = *this;
    def.m_isGenerated = true;
    return def;
}


bool MENU_DEF::IsNotMacOS()
{
#ifdef __WXMAC__
    return false;
#else
    return true;
#endif
}


MENU_DEF MENU_DEF::KeyOnlyOnMacOS() const
{
#ifdef __WXMAC__
    return KeyOnly();
#else
    return *this;
#endif
}


MENU_DEF MENU_DEF::WithCaption( const std::function<wxString( TOOL_MANAGER* )>& aCaption,
                                const std::function<bool( TOOL_MANAGER* )>&     aIsEnabled ) const
{
    MENU_DEF def = *this;
    def.m_caption = aCaption;
    def.m_isEnabled = aIsEnabled;
    return def;
}


MENU_DEF MENU_DEF::ByKey( const TOOL_ACTION& aAction ) const
{
    MENU_DEF def = *this;
    def.m_keyAction = &aAction;
    return def;
}


MENU_DEF MENU_DEF::WithLetterHints( const MENU_DEF& aNode )
{
    MENU_DEF hinted = aNode;

    for( MENU_DEF& child : hinted.m_children )
    {
        if( child.IsSeparator() || child.IsSlot() )
            continue;

        if( child.IsSubmenu() )
            child = WithLetterHints( child );
        else if( child.Key() )
        {
            const wxString hint = wxS( "\t" ) + wxString( child.Key() );

            child.m_label += hint;

            if( child.m_caption )
            {
                child.m_caption = [caption = child.m_caption, hint]( TOOL_MANAGER* aToolManager )
                {
                    return caption( aToolManager ) + hint;
                };
            }
        }
    }

    return hinted;
}


/// The letter after the first single `&` of \a aText, upper case; 0 when there is none
static wxUniChar markedLetter( const wxString& aText )
{
    for( size_t i = 0; i + 1 < aText.length(); ++i )
    {
        if( aText[i] != '&' )
            continue;

        if( aText[i + 1] == '&' )
        {
            ++i; // an escaped ampersand
            continue;
        }

        return wxUniChar( aText.Mid( i + 1, 1 ).Upper()[0] );
    }

    return 0;
}


wxUniChar MENU_DEF::Mnemonic() const
{
    return markedLetter( m_label );
}


static wxUniChar upperCase( wxUniChar aLetter )
{
    return wxString( aLetter ).Upper()[0];
}


wxUniChar MENU_DEF::Key() const
{
    return m_key ? upperCase( m_key ) : wxUniChar( 0 );
}


wxString MENU_DEF::MarkLabel( const wxString& aShown, wxUniChar aKey )
{
    // The right-hand column (a hint, an accelerator) is never marked
    const int       tab = aShown.Find( '\t' );
    const wxString  text = tab == wxNOT_FOUND ? aShown : aShown.Left( tab );
    const wxString  column = tab == wxNOT_FOUND ? wxString() : aShown.Mid( tab );
    const wxUniChar key = aKey ? upperCase( aKey ) : wxUniChar( 0 );

    if( key && markedLetter( text ) == key )
        return aShown;

    // The text without its single markers; a literal ampersand (`&&`) stays doubled
    wxString plain;

    for( size_t i = 0; i < text.length(); ++i )
    {
        if( text[i] != '&' )
        {
            plain += text[i];
        }
        else if( i + 1 < text.length() && text[i + 1] == '&' )
        {
            plain += wxS( "&&" );
            ++i;
        }
    }

    if( !key )
        return plain + column;

    // The first letter that is the key and starts a word, else the first that is the key; a doubled ampersand is not
    // a letter
    size_t found = wxString::npos;

    for( size_t i = 0; i < plain.length(); ++i )
    {
        if( plain[i] == '&' )
        {
            ++i;
            continue;
        }

        if( upperCase( plain[i] ) != key )
            continue;

        const bool isWordStart = i == 0 || !wxIsalnum( plain[i - 1] );

        if( isWordStart )
        {
            found = i;
            break;
        }

        if( found == wxString::npos )
            found = i;
    }

    if( found == wxString::npos )
        return plain + wxS( " (&" ) + wxString( key ) + wxS( ")" ) + column;

    return plain.Left( found ) + wxS( "&" ) + plain.Mid( found ) + column;
}


void MENU_DEF::Walk( const std::function<void( const MENU_DEF&, const std::vector<wxString>& )>& aVisitor ) const
{
    std::vector<wxString> path;

    std::function<void( const MENU_DEF& )> visit = [&]( const MENU_DEF& aNode )
    {
        for( const MENU_DEF& child : aNode.m_children )
        {
            aVisitor( child, path );

            if( !child.m_children.empty() )
            {
                path.push_back( child.m_label );
                visit( child );
                path.pop_back();
            }
        }
    };

    visit( *this );
}


std::vector<const TOOL_ACTION*> MENU_DEF::Actions() const
{
    std::vector<const TOOL_ACTION*> actions;

    Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                if( aNode.m_action )
                    actions.push_back( aNode.m_action );
            } );

    return actions;
}


bool MENU_DEF::Contains( const TOOL_ACTION& aAction ) const
{
    std::vector<const TOOL_ACTION*> actions = Actions();

    if( std::find( actions.begin(), actions.end(), &aAction ) != actions.end() )
        return true;

    bool isRunByKey = false;

    Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                isRunByKey = isRunByKey || aNode.m_keyAction == &aAction;
            } );

    return isRunByKey;
}


std::vector<std::string> MENU_DEF::Slots() const
{
    std::vector<std::string> slots;

    Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                if( aNode.IsSlot() )
                    slots.push_back( aNode.m_slot );
            } );

    return slots;
}


static wxString joinPath( const std::vector<wxString>& aPath, const wxString& aLeaf )
{
    wxString text;

    for( const wxString& part : aPath )
        text += ( text.IsEmpty() ? wxString() : wxString( wxS( " > " ) ) ) + part;

    if( aLeaf.IsEmpty() )
        return text;

    return text.IsEmpty() ? aLeaf : text + wxS( " > " ) + aLeaf;
}


/// The menus of a tree: the root's children are one menu (a menu bar) and so is each submenu.
static void collectMenus( const MENU_DEF& aNode, const std::vector<wxString>& aPath,
                          const std::function<void( const MENU_DEF&, const std::vector<wxString>& )>& aMenu )
{
    aMenu( aNode, aPath );

    for( const MENU_DEF& child : aNode.m_children )
    {
        if( child.m_children.empty() )
            continue;

        std::vector<wxString> path = aPath;
        path.push_back( child.m_label );
        collectMenus( child, path, aMenu );
    }
}


std::vector<wxString> MENU_DEF::DuplicateKeys() const
{
    std::vector<wxString> messages;

    collectMenus( *this, std::vector<wxString>(),
                  [&]( const MENU_DEF& aMenu, const std::vector<wxString>& aPath )
                  {
                      std::map<wxUniChar, std::vector<wxString>> byKey;

                      for( const MENU_DEF& entry : aMenu.m_children )
                      {
                          // An entry that is not there in this state (planning mode's Redefine Board Shape against the
                          // rules editor) takes no key from the one that is
                          if( entry.IsSeparator() || !entry.Key() || !entry.IsAvailable() )
                              continue;

                          byKey[entry.Key()].push_back( entry.m_label );
                      }

                      for( const auto& [key, labels] : byKey )
                      {
                          if( labels.size() < 2 )
                              continue;

                          wxString names;

                          for( const wxString& label : labels )
                              names += wxString::Format( wxS( " \"%s\"" ), label );

                          messages.push_back( wxString::Format( wxS( "menu \"%s\": key %c is shared by%s" ),
                                                                aPath.empty() ? wxString( wxS( "(top level)" ) )
                                                                              : joinPath( aPath, wxEmptyString ),
                                                                key.GetValue(), names ) );
                      }
                  } );

    return messages;
}


std::vector<wxString> MENU_DEF::EntriesWithoutKey() const
{
    std::vector<wxString> messages;

    Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& aPath )
            {
                if( !aNode.IsSeparator() && !aNode.IsSlot() && !aNode.m_isGenerated && !aNode.Key() )
                    messages.push_back( joinPath( aPath, aNode.m_label ) + wxS( " has no key" ) );
            } );

    return messages;
}


/// Whether \a aText has \a aLetter in either case
static bool hasLetter( const wxString& aText, wxUniChar aLetter )
{
    for( const wxUniChar character : aText )
    {
        if( upperCase( character ) == upperCase( aLetter ) )
            return true;
    }

    return false;
}


std::vector<wxString> MENU_DEF::LabelsMarkTheirKeys() const
{
    std::vector<wxString> messages;

    Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& aPath )
            {
                if( aNode.IsSeparator() || aNode.IsSlot() )
                    return;

                const wxString shown = aNode.MarkedLabel( aNode.m_label );

                // A label that marks nothing and lacks its key's letter is shown with " (&K)" after it, by design: the
                // key stands apart from the words (Cross Select Mode, #937)
                const bool isKeyApart = aNode.Key() && !aNode.Mnemonic()
                                        && !hasLetter( aNode.m_label.BeforeFirst( '\t' ), aNode.Key() );

                if( shown != aNode.m_label && !isKeyApart )
                    messages.push_back( joinPath( aPath, aNode.m_label ) + wxS( " is shown as \"" ) + shown
                                        + wxS( "\"" ) );
            } );

    return messages;
}


std::vector<wxString> MENU_DEF::UnresolvedActions( const std::list<TOOL_ACTION*>& aRegistered ) const
{
    std::vector<wxString> messages;

    Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& aPath )
            {
                wxString where = joinPath( aPath, aNode.m_label );

                if( aNode.IsSeparator() || aNode.IsSlot() )
                    return;

                if( aNode.m_children.empty() && !aNode.m_action )
                {
                    messages.push_back( where + wxS( ": a leaf with no action, or a submenu with no entries" ) );
                    return;
                }

                if( aNode.m_keyAction
                    && std::find( aRegistered.begin(), aRegistered.end(), aNode.m_keyAction ) == aRegistered.end() )
                    messages.push_back( where + wxS( ": the key sequence's action is not registered" ) );

                if( !aNode.m_action )
                    return;

                if( aNode.m_action->GetName().empty() )
                    messages.push_back( where + wxS( ": the action has no name, so nothing registers it" ) );
                else if( std::find( aRegistered.begin(), aRegistered.end(), aNode.m_action ) == aRegistered.end() )
                    messages.push_back( where + wxS( ": action " ) + wxString( aNode.m_action->GetName() )
                                        + wxS( " is not registered" ) );
            } );

    return messages;
}
