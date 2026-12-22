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

#include <wx/arrstr.h>
#include <wx/dcclient.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/menu.h>
#include <wx/menuitem.h>
#include <wx/listbox.h>
#include <wx/dataview.h>
#include <wx/radiobut.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/srchctrl.h>
#include <wx/stc/stc.h>
#include <wx/scrolbar.h>
#include <wx/grid.h>
#include <wx/propgrid/propgrid.h>
#include <wx/listctrl.h>
#include <wx/treectrl.h>
#include <wx/combobox.h>
#include <wx/hyperlink.h>
#include <wx/notebook.h>
#include <widgets/ui_common.h>

#include <algorithm>
#include <dialog_shim.h>
#include <pgm_base.h>
#include <wx/settings.h>
#include <settings/common_settings.h>
#include <bitmaps/bitmap_types.h>
#include <string_utils.h>
#include <kiplatform/ui.h>


const wxString KIUI::s_FocusStealableInputName = wxS( "KI_NOFOCUS" );
const wxString KIUI::s_KeyedInputName = wxS( "KI_KEYED_INPUT" );


int KIUI::GetStdMargin()
{
    // This is the value used in (most) wxFB dialogs
    return 5;
}


SEVERITY SeverityFromString( const wxString& aSeverity )
{
    if( aSeverity == wxT( "warning" ) )
        return RPT_SEVERITY_WARNING;
    else if( aSeverity == wxT( "ignore" ) )
        return RPT_SEVERITY_IGNORE;
    else
        return RPT_SEVERITY_ERROR;
}


wxString SeverityToString( const SEVERITY& aSeverity )
{
    if( aSeverity == RPT_SEVERITY_IGNORE )
        return wxT( "ignore" );
    else if( aSeverity == RPT_SEVERITY_WARNING )
        return wxT( "warning" );
    else
        return wxT( "error" );
}


wxSize KIUI::GetTextSize( const wxString& aSingleLine, wxWindow* aWindow )
{
    wxCoord width;
    wxCoord height;

    {
        wxClientDC dc( aWindow );
        dc.SetFont( aWindow->GetFont() );
        dc.GetTextExtent( aSingleLine, &width, &height );
    }

    return wxSize( width, height );
}


wxFont KIUI::GetMonospacedUIFont( int aRelativeSize )
{
    static const int guiFontSize = wxSystemSettings::GetFont( wxSYS_DEFAULT_GUI_FONT ).GetPointSize();

    wxFont font( guiFontSize + aRelativeSize, wxFONTFAMILY_MODERN, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL );

#ifdef __WXMAC__
    // https://trac.wxwidgets.org/ticket/19210
    if( font.GetFaceName().IsEmpty() )
        font.SetFaceName( wxS( "Menlo" ) );
#endif

    return font;
}


wxFont getGUIFont( wxWindow* aWindow, int aRelativeSize )
{
    wxFont font = aWindow->GetFont();

    font.SetPointSize( font.GetPointSize() + aRelativeSize );

    if( Pgm().GetCommonSettings() && Pgm().GetCommonSettings()->m_Appearance.apply_icon_scale_to_fonts )
        font.SetPointSize( KiROUND( KiIconScale( aWindow ) * font.GetPointSize() / 4.0 ) );

#ifdef KICAD_HOUSE_FONTS
    // The house interface family, at the size worked out above, also for a window that did not inherit it
    if( const wxString family = KIPLATFORM::UI::GetInterfaceFontFamily(); !family.IsEmpty() )
        font.SetFaceName( family );
#endif

#ifdef __WXMAC__
    // https://trac.wxwidgets.org/ticket/19210
    if( font.GetFaceName().IsEmpty() )
        font.SetFaceName( wxS( "San Francisco" ) );

    // OSX 10.1 .. 10.9: Lucida Grande
    // OSX 10.10:        Helvetica Neue
    // OSX 10.11 .. :    San Francisco
#endif

    return font;
}


wxFont KIUI::GetStatusFont( wxWindow* aWindow )
{
#ifdef __WXMAC__
    int scale = -2;
#else
    int scale = 0;
#endif

    return getGUIFont( aWindow, scale );
}


wxFont KIUI::GetDockedPaneFont( wxWindow* aWindow )
{
#ifdef __WXMAC__
    int scale = -1;
#else
    int scale = 0;
#endif

    return getGUIFont( aWindow, scale );
}


wxFont KIUI::GetInfoFont( wxWindow* aWindow )
{
    return getGUIFont( aWindow, -1 );
}


wxFont KIUI::GetSmallInfoFont( wxWindow* aWindow )
{
    return getGUIFont( aWindow, -2 );
}


wxFont KIUI::GetControlFont( wxWindow* aWindow )
{
    return getGUIFont( aWindow, 0 );
}


bool KIUI::EnsureTextCtrlWidth( wxTextCtrl* aCtrl, const wxString* aString )
{
    wxWindow* window = aCtrl->GetParent();

    if( !window )
        window = aCtrl;

    wxString ctrlText;

    if( !aString )
    {
        ctrlText = aCtrl->GetValue();
        aString = &ctrlText;
    }

    wxSize textz = GetTextSize( *aString, window );
    wxSize ctrlz = aCtrl->GetSize();

    if( ctrlz.GetWidth() < textz.GetWidth() + 10 )
    {
        ctrlz.SetWidth( textz.GetWidth() + 10 );
        aCtrl->SetSizeHints( ctrlz );
        return true;
    }

    return false;
}


void KIUI::FollowSystemLinkColour( wxHyperlinkCtrl* aLink )
{
#ifdef __WXMAC__
    // The visited purple is fixed for both themes, so a clicked link takes the link colour too
    auto apply = [aLink]()
    {
        wxColour colour = wxSystemSettings::GetColour( wxSYS_COLOUR_HOTLIGHT );

        aLink->SetNormalColour( colour );
        aLink->SetVisitedColour( colour );
    };

    apply();

    aLink->Bind( wxEVT_SYS_COLOUR_CHANGED,
                 [apply]( wxSysColourChangedEvent& aEvent )
                 {
                     apply();
                     aEvent.Skip();
                 } );
#else
    wxUnusedVar( aLink );
#endif
}


wxString KIUI::EllipsizeStatusText( wxWindow* aWindow, const wxString& aString )
{
    wxString msg = UnescapeString( aString );

    msg.Replace( wxT( "\n" ), wxT( " " ) );
    msg.Replace( wxT( "\r" ), wxT( " " ) );
    msg.Replace( wxT( "\t" ), wxT( " " ) );

    wxClientDC dc( aWindow );
    int        statusWidth = aWindow->GetSize().GetWidth();

    // 30% of the first 800 pixels plus 60% of the remaining width
    int textWidth = std::min( statusWidth, 800 ) * 0.3 + std::max( statusWidth - 800, 0 ) * 0.6;

    return wxControl::Ellipsize( msg, dc, wxELLIPSIZE_END, textWidth );
}


wxString KIUI::EllipsizeMenuText( const wxString& aString )
{
    wxString msg = UnescapeString( aString );

    msg.Replace( wxT( "\n" ), wxT( " " ) );
    msg.Replace( wxT( "\r" ), wxT( " " ) );
    msg.Replace( wxT( "\t" ), wxT( " " ) );

    if( msg.Length() > 36 )
        msg = msg.Left( 34 ) + wxT( "..." );

    return msg;
}


wxString KIUI::WrapText( wxWindow* aWindow, const wxString& aText, int aWidth )
{
    wxClientDC dc( aWindow );
    dc.SetFont( aWindow->GetFont() );

    auto measure = [&]( const wxString& aLine )
    {
        return dc.GetTextExtent( aLine ).x;
    };

    wxString wrapped;

    for( const wxString& line : wxSplit( aText, '\n', '\0' ) )
    {
        wxString current;

        for( wxString word : wxSplit( line, ' ', '\0' ) )
        {
            const bool isPath = word.Contains( wxS( "/" ) ) || word.Contains( wxS( "\\" ) );

            if( isPath && measure( word ) > aWidth )
                word = wxControl::Ellipsize( word, dc, wxELLIPSIZE_MIDDLE, aWidth, wxELLIPSIZE_FLAGS_NONE );

            const wxString joined = current.IsEmpty() ? word : current + wxS( " " ) + word;

            if( measure( joined ) <= aWidth )
            {
                current = joined;
                continue;
            }

            if( !current.IsEmpty() )
            {
                wrapped += current + wxS( "\n" );
                current.clear();
            }

            for( const wxString& cluster : SplitGraphemeClusters( word ) )
            {
                if( !current.IsEmpty() && measure( current + cluster ) > aWidth )
                {
                    wrapped += current + wxS( "\n" );
                    current.clear();
                }

                current += cluster;
            }
        }

        wrapped += current + wxS( "\n" );
    }

    wrapped.RemoveLast();
    return wrapped;
}


void KIUI::SelectReferenceNumber( wxTextEntry* aTextEntry )
{
    wxString ref = aTextEntry->GetValue();

    if( ref.find_first_of( '?' ) != ref.npos )
    {
        aTextEntry->SetSelection( ref.find_first_of( '?' ), ref.find_last_of( '?' ) + 1 );
    }
    else if( ref.find_first_of( '*' ) != ref.npos )
    {
        aTextEntry->SetSelection( ref.find_first_of( '*' ), ref.find_last_of( '*' ) + 1 );
    }
    else
    {
        wxString num = ref;

        while( !num.IsEmpty() && ( !isdigit( num.Last() ) || !isdigit( num.GetChar( 0 ) ) ) )
        {
            // Trim non-digit from end
            if( !isdigit( num.Last() ) )
                num.RemoveLast();

            // Trim non-digit from the start
            if( !num.IsEmpty() && !isdigit( num.GetChar( 0 ) ) )
                num = num.Right( num.Length() - 1 );
        }

        aTextEntry->SetSelection( ref.Find( num ), ref.Find( num ) + num.Length() );

        if( num.IsEmpty() )
            aTextEntry->SetSelection( -1, -1 );
    }
}


KIUI::CONTROL_KIND KIUI::ControlKindOf( const wxWindow* aWindow )
{
    if( !aWindow )
        return CONTROL_KIND::OTHER;

    // Ahead of the text entry and the choice, which a combo box is as well (which of them depends on the platform)
    if( dynamic_cast<const wxComboBox*>( aWindow ) )
        return CONTROL_KIND::COMBO_BOX;

    if( dynamic_cast<const wxSpinCtrl*>( aWindow ) || dynamic_cast<const wxSpinCtrlDouble*>( aWindow ) )
        return CONTROL_KIND::SPIN_BOX;

    if( dynamic_cast<const wxTextEntry*>( aWindow ) || dynamic_cast<const wxStyledTextCtrl*>( aWindow )
        || dynamic_cast<const wxSearchCtrl*>( aWindow ) )
    {
        return CONTROL_KIND::TEXT_BOX;
    }

    if( dynamic_cast<const wxCheckBox*>( aWindow ) )
        return CONTROL_KIND::CHECK_BOX;

    if( dynamic_cast<const wxRadioButton*>( aWindow ) )
        return CONTROL_KIND::RADIO_BUTTON;

    if( dynamic_cast<const wxChoice*>( aWindow ) )
        return CONTROL_KIND::CHOICE;

    if( dynamic_cast<const wxListBox*>( aWindow ) )
        return CONTROL_KIND::LIST_BOX;

    if( dynamic_cast<const wxSlider*>( aWindow ) )
        return CONTROL_KIND::SLIDER;

    if( dynamic_cast<const wxDataViewCtrl*>( aWindow ) )
        return CONTROL_KIND::DATA_VIEW;

    if( dynamic_cast<const wxListCtrl*>( aWindow ) )
        return CONTROL_KIND::LIST_CONTROL;

    if( dynamic_cast<const wxTreeCtrl*>( aWindow ) )
        return CONTROL_KIND::TREE;

    if( dynamic_cast<const wxGrid*>( aWindow ) )
        return CONTROL_KIND::GRID;

    if( dynamic_cast<const wxPropertyGrid*>( aWindow ) )
        return CONTROL_KIND::PROPERTY_GRID;

    if( aWindow->GetName() == s_KeyedInputName )
        return CONTROL_KIND::KEYED_INPUT;

    return CONTROL_KIND::OTHER;
}


KIUI::CONTROL_TRAITS KIUI::TraitsOf( CONTROL_KIND aKind )
{
    // clang-format off
    switch( aKind )
    {
    //                                      isInputControl  doesTakeText  doesKeepKeysInside  doesPassLettersAndChords
    case CONTROL_KIND::OTHER:         return { false,         false,        false,              false };
    case CONTROL_KIND::TEXT_BOX:      return { true,          true,         false,              false };
    case CONTROL_KIND::COMBO_BOX:     return { true,          true,         true,               false };
    case CONTROL_KIND::SPIN_BOX:      return { true,          true,         false,              false };
    case CONTROL_KIND::CHECK_BOX:     return { true,          false,        false,              true  };
    case CONTROL_KIND::RADIO_BUTTON:  return { true,          false,        false,              true  };
    case CONTROL_KIND::CHOICE:        return { true,          false,        true,               false };
    case CONTROL_KIND::LIST_BOX:      return { true,          false,        true,               false };
    case CONTROL_KIND::SLIDER:        return { true,          false,        true,               false };
    case CONTROL_KIND::KEYED_INPUT:   return { true,          false,        false,              false };

    // Only by the window inside it that has the focus: see IsInputControlFocused()
    case CONTROL_KIND::DATA_VIEW:     return { false,         false,        true,               false };

    case CONTROL_KIND::LIST_CONTROL:  return { false,         false,        true,               false };
    case CONTROL_KIND::TREE:          return { false,         false,        true,               false };
    case CONTROL_KIND::GRID:          return { false,         false,        true,               false };

    // For the keys DoesPropertyGridKeepKey() gives it
    case CONTROL_KIND::PROPERTY_GRID: return { false,         false,        true,               false };
    }
    // clang-format on

    return { false, false, false, false };
}


bool KIUI::IsInputControlFocused( wxWindow* aFocus )
{
    if( aFocus == nullptr )
        aFocus = wxWindow::FindFocus();

    if( !aFocus )
        return false;

    // These widgets are never considered focused
    if( aFocus->GetName() == s_FocusStealableInputName )
        return false;

    // In a data view drawn by wxWidgets the focus is on its main window, a class that the header does not export. A
    // native data view (GTK, macOS) has the focus itself, and is not counted.
    return TraitsOf( ControlKindOf( aFocus ) ).isInputControl
           || ControlKindOf( aFocus->GetParent() ) == CONTROL_KIND::DATA_VIEW;
}


bool KIUI::IsTextInputFocused( wxWindow* aFocus )
{
    if( aFocus == nullptr )
        aFocus = wxWindow::FindFocus();

    return TraitsOf( ControlKindOf( aFocus ) ).doesTakeText;
}


bool KIUI::DoesPropertyGridKeepKey( bool aIsEditorFocused, int aKeyCode, int aModifiers )
{
    if( aIsEditorFocused || aKeyCode == WXK_NONE )
        return true;

    // Only a Ctrl chord goes to the editor; the plain keys navigate the grid or start an edit
    if( ( aModifiers & wxMOD_CONTROL ) == 0 || ( aModifiers & wxMOD_ALT ) != 0 )
        return true;

    const bool isControlOnly = ( aModifiers & ~wxMOD_CONTROL ) == 0;

    // The clipboard keys the grid binds: Ctrl+C and Ctrl+Insert copy, Ctrl+V pastes
    return isControlOnly && ( aKeyCode == 'C' || aKeyCode == 'V' || aKeyCode == WXK_INSERT );
}


bool KIUI::IsKeyConsumerFocused( wxWindow* aFocus, int aKeyCode, int aModifiers )
{
    if( aFocus == nullptr )
        aFocus = wxWindow::FindFocus();

    if( !aFocus )
        return false;

    if( IsTextInputFocused( aFocus ) )
        return true;

    // The focus sits on a child of these (a grid's window, a property grid's editor, a data view's main window)
    for( wxWindow* window = aFocus; window && !window->IsTopLevel(); window = window->GetParent() )
    {
        const CONTROL_KIND kind = ControlKindOf( window );

        if( kind == CONTROL_KIND::PROPERTY_GRID )
        {
            // Inside the grid (its editor) the grid's controls keep every key. On the grid itself, with no editor
            // open, only the keys the grid binds are its own: Ctrl+Z undoes the document (#480).
            const bool isEditorFocused = window != aFocus || static_cast<wxPropertyGrid*>( window )->IsEditorFocused();

            if( DoesPropertyGridKeepKey( isEditorFocused, aKeyCode, aModifiers ) )
                return true;

            continue;
        }

        if( TraitsOf( kind ).doesKeepKeysInside )
            return true;
    }

    return false;
}


bool KIUI::IsInputControlEditable( wxWindow* aFocus )
{
    wxTextEntry*      textEntry = dynamic_cast<wxTextEntry*>( aFocus );
    wxStyledTextCtrl* styledText = dynamic_cast<wxStyledTextCtrl*>( aFocus );
    wxSearchCtrl*     searchCtrl = dynamic_cast<wxSearchCtrl*>( aFocus );

    if( textEntry )
        return textEntry->IsEditable();
    else if( styledText )
        return styledText->IsEditable();
    else if( searchCtrl )
        return searchCtrl->IsEditable();

    // Must return true if we can't determine the state, intentionally true for non inputs as well.
    return true;
}


bool KIUI::IsModalDialogFocused()
{
    return !Pgm().m_ModalDialogs.empty();
}


void KIUI::Disable( wxWindow* aWindow )
{
    wxScrollBar*      scrollBar = dynamic_cast<wxScrollBar*>( aWindow );
    wxHyperlinkCtrl*  hyperlink = dynamic_cast<wxHyperlinkCtrl*>( aWindow );
    wxGrid*           grid = dynamic_cast<wxGrid*>( aWindow );
    wxStyledTextCtrl* scintilla = dynamic_cast<wxStyledTextCtrl*>( aWindow );
    wxControl*        control = dynamic_cast<wxControl*>( aWindow );

    if( scrollBar || hyperlink )
    {
        // Leave navigation controls active
    }
    else if( grid )
    {
        for( int row = 0; row < grid->GetNumberRows(); ++row )
        {
            for( int col = 0; col < grid->GetNumberCols(); ++col )
                grid->SetReadOnly( row, col );
        }
    }
    else if( scintilla )
    {
        scintilla->SetReadOnly( true );
    }
    else if( control )
    {
        control->Disable();
    }
    else
    {
        for( wxWindow* child : aWindow->GetChildren() )
            Disable( child );
    }
}


void KIUI::AddBitmapToMenuItem( wxMenuItem* aMenu, const wxBitmapBundle& aImage )
{
    // Retrieve the global application show icon option:
    bool useImagesInMenus = Pgm().GetCommonSettings() && Pgm().GetCommonSettings()->m_Appearance.use_icons_in_menus;

    wxItemKind menu_type = aMenu->GetKind();

    if( useImagesInMenus && menu_type != wxITEM_CHECK && menu_type != wxITEM_RADIO )
        aMenu->SetBitmap( aImage );
}


wxMenuItem* KIUI::AddMenuItem( wxMenu* aMenu, int aId, const wxString& aText, const wxBitmapBundle& aImage,
                               wxItemKind aType )
{
    wxMenuItem* item = new wxMenuItem( aMenu, aId, aText, wxEmptyString, aType );
    AddBitmapToMenuItem( item, aImage );

    aMenu->Append( item );

    return item;
}


wxMenuItem* KIUI::AddMenuItem( wxMenu* aMenu, int aId, const wxString& aText, const wxString& aHelpText,
                               const wxBitmapBundle& aImage, wxItemKind aType )
{
    wxMenuItem* item = new wxMenuItem( aMenu, aId, aText, aHelpText, aType );
    AddBitmapToMenuItem( item, aImage );

    aMenu->Append( item );

    return item;
}


wxMenuItem* KIUI::AddMenuItem( wxMenu* aMenu, wxMenu* aSubMenu, int aId, const wxString& aText,
                               const wxBitmapBundle& aImage )
{
    wxMenuItem* item = new wxMenuItem( aMenu, aId, aText );
    item->SetSubMenu( aSubMenu );
    AddBitmapToMenuItem( item, aImage );

    aMenu->Append( item );

    return item;
}


wxMenuItem* KIUI::AddMenuItem( wxMenu* aMenu, wxMenu* aSubMenu, int aId, const wxString& aText,
                               const wxString& aHelpText, const wxBitmapBundle& aImage )
{
    wxMenuItem* item = new wxMenuItem( aMenu, aId, aText, aHelpText );
    item->SetSubMenu( aSubMenu );
    AddBitmapToMenuItem( item, aImage );

    aMenu->Append( item );

    return item;
}


int FindNotebookPage( wxNotebook* aNotebook, wxWindow* aChildWindow )
{
    wxWindow* candidate = aChildWindow;

    while( candidate && candidate->GetParent() != aNotebook )
        candidate = candidate->GetParent();

    if( candidate )
        return aNotebook->FindPage( candidate );

    return 0;
}
