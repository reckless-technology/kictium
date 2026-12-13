/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#include <widgets/wx_treebook.h>
#include <wx/dataview.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stc/stc.h>
#include <wx/treectrl.h>
#include <dialog_shim.h>
#include <kiplatform/ui.h>
#include <scoped_set_reset.h>

#include <utility>


namespace
{
/**
 * True when a window, or one inside it, scrolls what it holds: a grid, list, tree, text editor or scrolled panel.
 * Its best size grows with its content, so a page around it that scrolled too would show it at full length and
 * scroll the page instead of the list.
 */
bool scrollsItsOwnContent( wxWindow* aWindow )
{
    if( dynamic_cast<wxScrollHelperBase*>( aWindow ) || dynamic_cast<wxDataViewCtrl*>( aWindow )
        || dynamic_cast<wxTreeCtrl*>( aWindow ) || dynamic_cast<wxListCtrl*>( aWindow )
        || dynamic_cast<wxListBox*>( aWindow ) || dynamic_cast<wxStyledTextCtrl*>( aWindow ) )
    {
        return true;
    }

    for( wxWindow* child : aWindow->GetChildren() )
    {
        if( !child->IsTopLevel() && scrollsItsOwnContent( child ) )
            return true;
    }

    return false;
}
} // namespace


/**
 * A page of the book. When the dialog cannot be made tall enough for it, as on a small display, the page scrolls
 * vertically rather than squeezing its rows onto each other (#243), and when it cannot be made wide enough, the page
 * scrolls sideways rather than cutting its pop-ups short (#632). Where there is room nothing changes: its best size is
 * its contents', as a plain panel's is, and no scroll bar shows. A page whose contents scroll by themselves never
 * scrolls as a whole.
 */
class SCROLLED_PAGE : public wxScrolledWindow
{
public:
    explicit SCROLLED_PAGE( WX_TREEBOOK* aBook ) :
            wxScrolledWindow( aBook, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                              wxTAB_TRAVERSAL | wxVSCROLL | wxHSCROLL ),
            m_mainSizer( new wxBoxSizer( wxVERTICAL ) ),
            m_contents( nullptr )
    {
        SetSizer( m_mainSizer );
        ShowScrollbars( wxSHOW_SB_DEFAULT, wxSHOW_SB_DEFAULT );
        SetScrollRate( 0, 0 );
    }

    wxWindow* Contents() const { return m_contents; }

    /// Hold a page built with this one as its parent
    void SetContents( wxWindow* aContents )
    {
        m_contents = aContents;
        m_mainSizer->Add( m_contents, 1, wxEXPAND, 5 );
        const int scrollRate = scrollsItsOwnContent( m_contents ) ? 0 : FromDIP( 10 );
        SetScrollRate( scrollRate, scrollRate );
        FitInside();
        m_mainSizer->Layout();
    }

protected:
    void destroyContents()
    {
        m_contents->Destroy();
        m_contents = nullptr;
        SetScrollRate( 0, 0 );
    }

    /// Its contents' size, whatever scroll bars it shows at the moment: wx's own best size adds the room the bars
    /// take, so a page that showed them while its dialog was being fitted would ask for that room for good (#632)
    wxSize DoGetBestSize() const override { return m_mainSizer->GetMinSize(); }

private:
    wxSizer*  m_mainSizer;
    wxWindow* m_contents;
};


class LAZY_PAGE : public SCROLLED_PAGE
{
public:
    LAZY_PAGE( WX_TREEBOOK* aBook, std::function<wxWindow*( wxWindow* aParent )> aLazyCtor ) :
            SCROLLED_PAGE( aBook ),
            m_book( aBook ),
            m_lazyCtor( std::move( aLazyCtor ) ),
            m_active( false )
    {
    }

    wxWindow* Resolve()
    {
        build();
        m_active = true;
        return Contents();
    }

    wxWindow* ResolveForSearch()
    {
        if( !Contents() )
        {
            build();

            // Some panels finish building their controls in Show(), e.g. colour swatches
            Contents()->Show( true );
        }

        return Contents();
    }

    void Release()
    {
        if( m_active || !Contents() )
            return;

        destroyContents();
    }

    bool IsActive() const { return m_active; }

    bool Validate() override { return !m_active || SCROLLED_PAGE::Validate(); }

    bool TransferDataFromWindow() override { return !m_active || SCROLLED_PAGE::TransferDataFromWindow(); }

    bool Show( bool show ) override
    {
        if( show )
            Resolve();

        // The contents have been created as a child window of LAZY_PAGE, and have been added to
        // its sizer.  So wxPanel::Show() should call the contents' Show() method,
        // whether overridden or not.  Only it doesn't, so we call it directly here.
        if( show && Contents() )
            Contents()->Show( true );

        return SCROLLED_PAGE::Show( show );
    }

private:
    void build()
    {
        if( Contents() )
            return;

        SCOPED_SET_RESET building( m_book->m_buildingPage, true );

        SetContents( m_lazyCtor( this ) );

        Contents()->TransferDataToWindow();

        // A page built after its dialog was shown missed the dialog's fit, and its choices hold their items only now
        // (#632)
        if( KIPLATFORM::UI::FitChoicesToLabels( Contents() ) )
            GetSizer()->Layout();

        if( DIALOG_SHIM* dlg = dynamic_cast<DIALOG_SHIM*>( wxGetTopLevelParent( this ) ) )
            dlg->SelectAllInTextCtrls( GetChildren() );
    }

    WX_TREEBOOK*                                  m_book;
    std::function<wxWindow*( wxWindow* aParent )> m_lazyCtor;

    bool m_active; ///< Shown or resolved for editing, so it takes part in validation
};


WX_TREEBOOK::WX_TREEBOOK( wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
                          const wxString& name ) :
        wxTreebook( parent, id, pos, size, style, name ),
        m_resolvingForSearch( false ),
        m_buildingPage( false )
{
}


bool WX_TREEBOOK::AddLazyPage( std::function<wxWindow*( wxWindow* aParent )> aLazyCtor, const wxString& text,
                               bool bSelect, int imageId )
{
    return AddPage( new LAZY_PAGE( this, std::move( aLazyCtor ) ), text, bSelect, imageId );
}


bool WX_TREEBOOK::AddScrolledPage( wxWindow* aPage, const wxString& text, bool bSelect, int imageId )
{
    SCROLLED_PAGE* scrolledPage = new SCROLLED_PAGE( this );

    aPage->Reparent( scrolledPage );
    scrolledPage->SetContents( aPage );

    return AddPage( scrolledPage, text, bSelect, imageId );
}


bool WX_TREEBOOK::AddLazySubPage( std::function<wxWindow*( wxWindow* aParent )> aLazyCtor, const wxString& text,
                                  bool bSelect, int imageId )
{
    return AddSubPage( new LAZY_PAGE( this, std::move( aLazyCtor ) ), text, bSelect, imageId );
}


bool WX_TREEBOOK::InsertLazySubPage( size_t aPos, std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                                     const wxString& text, bool bSelect, int imageId )
{
    return InsertSubPage( aPos, new LAZY_PAGE( this, std::move( aLazyCtor ) ), text, bSelect, imageId );
}


wxWindow* WX_TREEBOOK::ResolvePage( size_t aPage )
{
    wxWindow* page = GetPage( aPage );

    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( page ) )
        return m_resolvingForSearch ? lazyPage->ResolveForSearch() : lazyPage->Resolve();

    if( SCROLLED_PAGE* scrolledPage = dynamic_cast<SCROLLED_PAGE*>( page ) )
        return scrolledPage->Contents();

    return page;
}


wxWindow* WX_TREEBOOK::ResolvePageForSearch( size_t aPage )
{
    // Pages resolved by another page's constructor must stay passive too.
    SCOPED_SET_RESET resolvingForSearch( m_resolvingForSearch, true );

    return ResolvePage( aPage );
}


wxWindow* WX_TREEBOOK::GetResolvedPage( size_t aPage ) const
{
    wxWindow* page = GetPage( aPage );

    if( SCROLLED_PAGE* scrolledPage = dynamic_cast<SCROLLED_PAGE*>( page ) )
        return scrolledPage->Contents();

    return page;
}


void WX_TREEBOOK::ReleasePageBuiltForSearch( size_t aPage )
{
    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) )
        lazyPage->Release();
}


bool WX_TREEBOOK::IsPageActive( size_t aPage ) const
{
    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) )
        return lazyPage->IsActive();

    return true;
}


bool WX_TREEBOOK::IsLazyPage( size_t aPage ) const
{
    return dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) != nullptr;
}


bool WX_TREEBOOK::IsPageBuilt( size_t aPage ) const
{
    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) )
        return lazyPage->Contents() != nullptr;

    return true;
}


bool WX_TREEBOOK::IsGroupPage( size_t aPage ) const
{
    wxWindow* page = GetPage( aPage );

    // A page of contents is held in a SCROLLED_PAGE, which on macOS has scroll bars among its children whether or not
    // anything is built in it; a group node is a plain panel holding nothing
    return page && !dynamic_cast<SCROLLED_PAGE*>( page ) && page->GetChildren().IsEmpty();
}
