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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <dialogs/dialog_find_similar.h>

#include <algorithm>

#include <memory>

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dataview.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/intl.h>


namespace
{
DIALOG_FIND_SIMILAR::OPTIONS s_options;

const wxString anyText = wxS( "Any" );
const wxString sameText = wxS( "Same" );
const wxString differentText = wxS( "Different" );
} // namespace


/// The rows of the grid: three group nodes, and under each the template's properties that belong to it.
class FIND_SIMILAR_MODEL : public wxDataViewModel
{
public:
    struct NODE
    {
        NODE*               m_parent = nullptr;
        int                 m_row = -1; ///< Index into the criteria's rows, or -1 for a group
        FIND_SIMILAR::GROUP m_group = FIND_SIMILAR::GROUP::KIND;
        std::vector<NODE*>  m_children;
    };

    explicit FIND_SIMILAR_MODEL( FIND_SIMILAR& aCriteria ) :
            m_criteria( aCriteria )
    {
        for( FIND_SIMILAR::GROUP group :
             { FIND_SIMILAR::GROUP::KIND, FIND_SIMILAR::GROUP::OBJECT_SPECIFIC, FIND_SIMILAR::GROUP::GRAPHICAL } )
        {
            m_nodes.push_back( std::make_unique<NODE>() );
            NODE* groupNode = m_nodes.back().get();
            groupNode->m_group = group;

            for( size_t index = 0; index < m_criteria.Rows().size(); ++index )
            {
                if( m_criteria.Rows()[index].m_group != group )
                    continue;

                m_nodes.push_back( std::make_unique<NODE>() );
                NODE* rowNode = m_nodes.back().get();
                rowNode->m_parent = groupNode;
                rowNode->m_row = static_cast<int>( index );
                rowNode->m_group = group;
                groupNode->m_children.push_back( rowNode );
            }

            if( !groupNode->m_children.empty() )
                m_groups.push_back( groupNode );
        }
    }

    const std::vector<NODE*>& Groups() const { return m_groups; }

    unsigned int GetColumnCount() const override { return 3; }
    wxString     GetColumnType( unsigned int ) const override { return wxS( "string" ); }

    static wxString ModeText( FIND_SIMILAR::MODE aMode )
    {
        switch( aMode )
        {
        case FIND_SIMILAR::MODE::SAME: return sameText;
        case FIND_SIMILAR::MODE::DIFFERENT: return differentText;
        default: return anyText;
        }
    }

    void GetValue( wxVariant& aVariant, const wxDataViewItem& aItem, unsigned int aColumn ) const override
    {
        const NODE* node = static_cast<const NODE*>( aItem.GetID() );

        if( !node )
            return;

        if( node->m_row < 0 )
        {
            aVariant = aColumn == 0 ? FIND_SIMILAR::GroupTitle( node->m_group ) : wxString();
            return;
        }

        const FIND_SIMILAR::ROW& row = m_criteria.Rows()[node->m_row];

        switch( aColumn )
        {
        case 0: aVariant = wxGetTranslation( row.DisplayName() ); break;
        case 1: aVariant = row.m_displayValue; break;
        default: aVariant = wxGetTranslation( ModeText( row.m_mode ) ); break;
        }
    }

    bool SetValue( const wxVariant& aVariant, const wxDataViewItem& aItem, unsigned int aColumn ) override
    {
        const NODE* node = static_cast<const NODE*>( aItem.GetID() );

        if( !node || node->m_row < 0 || aColumn != 2 )
            return false;

        // The choice renderer hands back what it was shown, which is the translated text
        wxString text = aVariant.GetString();
        auto&    mode = m_criteria.Rows()[node->m_row].m_mode;

        if( text == wxGetTranslation( sameText ) )
            mode = FIND_SIMILAR::MODE::SAME;
        else if( text == wxGetTranslation( differentText ) )
            mode = FIND_SIMILAR::MODE::DIFFERENT;
        else
            mode = FIND_SIMILAR::MODE::ANY;

        return true;
    }

    wxDataViewItem GetParent( const wxDataViewItem& aItem ) const override
    {
        const NODE* node = static_cast<const NODE*>( aItem.GetID() );

        return wxDataViewItem( node ? node->m_parent : nullptr );
    }

    bool IsContainer( const wxDataViewItem& aItem ) const override
    {
        const NODE* node = static_cast<const NODE*>( aItem.GetID() );

        return !node || node->m_row < 0;
    }

    unsigned int GetChildren( const wxDataViewItem& aItem, wxDataViewItemArray& aChildren ) const override
    {
        const NODE* node = static_cast<const NODE*>( aItem.GetID() );

        if( !node )
        {
            for( NODE* group : m_groups )
                aChildren.Add( wxDataViewItem( group ) );
        }
        else
        {
            for( NODE* child : node->m_children )
                aChildren.Add( wxDataViewItem( child ) );
        }

        return aChildren.GetCount();
    }

    /// The row node for an item, or null for a group
    int RowOf( const wxDataViewItem& aItem ) const
    {
        const NODE* node = static_cast<const NODE*>( aItem.GetID() );

        return node ? node->m_row : -1;
    }

    FIND_SIMILAR& Criteria() { return m_criteria; }

private:
    FIND_SIMILAR&                      m_criteria;
    std::vector<std::unique_ptr<NODE>> m_nodes;
    std::vector<NODE*>                 m_groups;
};


DIALOG_FIND_SIMILAR::DIALOG_FIND_SIMILAR( wxWindow* aParent, FIND_SIMILAR& aCriteria, HANDLER aHandler ) :
        DIALOG_FIND_SIMILAR( aParent, aCriteria, std::move( aHandler ), CAPABILITIES() )
{
}


DIALOG_FIND_SIMILAR::DIALOG_FIND_SIMILAR( wxWindow* aParent, FIND_SIMILAR& aCriteria, HANDLER aHandler,
                                          const CAPABILITIES& aCapabilities ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Find Similar Objects" ), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, wxS( "DIALOG_FIND_SIMILAR" ) ),
        m_criteria( aCriteria ),
        m_handler( std::move( aHandler ) )
{
    wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

    m_grid = new wxDataViewCtrl( this, wxID_ANY, wxDefaultPosition, FromDIP( wxSize( 760, 420 ) ),
                                 wxDV_SINGLE | wxDV_ROW_LINES );
    m_grid->SetName( wxS( "FindSimilarGrid" ) );

    m_model = new FIND_SIMILAR_MODEL( aCriteria );
    m_grid->AssociateModel( m_model );
    m_model->DecRef();

    // The Property column is as wide as the longest name, and the rows sit under a group's arrow
    int propertyWidth = FromDIP( 150 );

    for( const FIND_SIMILAR::ROW& row : aCriteria.Rows() )
        propertyWidth = std::max( propertyWidth, GetTextExtent( wxGetTranslation( row.DisplayName() ) ).GetWidth() );

    propertyWidth += FromDIP( 60 );

    // A group is a row of its own, so the title sits in the first column and the group collapses like a tree node
    m_grid->AppendTextColumn( _( "Property" ), 0, wxDATAVIEW_CELL_INERT, propertyWidth );
    m_grid->AppendTextColumn( _( "Value" ), 1, wxDATAVIEW_CELL_INERT, FromDIP( 260 ) );

    wxArrayString choices;
    choices.Add( wxGetTranslation( anyText ) );
    choices.Add( wxGetTranslation( sameText ) );
    choices.Add( wxGetTranslation( differentText ) );

    m_grid->AppendColumn( new wxDataViewColumn( _( "Match" ),
                                                new wxDataViewChoiceRenderer( choices, wxDATAVIEW_CELL_EDITABLE ), 2,
                                                FromDIP( 110 ), wxALIGN_LEFT, wxDATAVIEW_COL_RESIZABLE ) );

    for( FIND_SIMILAR_MODEL::NODE* group : m_model->Groups() )
        m_grid->Expand( wxDataViewItem( group ) );

    // Start on the first row, so the keyboard works at once
    if( !m_model->Groups().empty() && !m_model->Groups().front()->m_children.empty() )
        m_grid->Select( wxDataViewItem( m_model->Groups().front()->m_children.front() ) );

    sizer->Add( m_grid, 1, wxEXPAND | wxALL, 10 );

    wxStaticBoxSizer* optionsBox = new wxStaticBoxSizer( wxVERTICAL, this, _( "Options" ) );
    wxWindow*         box = optionsBox->GetStaticBox();
    wxGridSizer*      optionsGrid = new wxGridSizer( 2, 5, 15 );

    m_zoomMatching = new wxCheckBox( box, wxID_ANY, _( "Zoom Matching" ) );
    m_selectMatched = new wxCheckBox( box, wxID_ANY, _( "Select Matched" ) );
    m_clearExisting = new wxCheckBox( box, wxID_ANY, _( "Clear Existing" ) );
    m_createExpression = new wxCheckBox( box, wxID_ANY, _( "Create Expression" ) );
    m_openProperties = new wxCheckBox( box, wxID_ANY, _( "Open Properties" ) );

    m_createExpression->SetToolTip( _( "Write the rules as a query expression, select with it, and show it here" ) );

    if( !aCapabilities.m_canCreateExpression )
    {
        m_createExpression->Disable();
        m_createExpression->SetToolTip( _( "This editor has no query expressions." ) );
    }

    m_zoomMatching->SetValue( s_options.m_zoomMatching );
    m_selectMatched->SetValue( s_options.m_selectMatched );
    m_clearExisting->SetValue( s_options.m_clearExisting );
    m_openProperties->SetValue( s_options.m_openProperties );
    m_createExpression->SetValue( aCapabilities.m_canCreateExpression && s_options.m_createExpression );

    for( wxCheckBox* checkBox :
         { m_zoomMatching, m_selectMatched, m_clearExisting, m_createExpression, m_openProperties } )
    {
        optionsGrid->Add( checkBox, 0, wxALL, 3 );
    }

    optionsBox->Add( optionsGrid, 0, wxEXPAND | wxALL, 5 );

    if( aCapabilities.m_canMask )
    {
        // Altium's Normal, Mask and Dim: what the objects that did not match look like after Apply
        wxBoxSizer* modeRow = new wxBoxSizer( wxHORIZONTAL );

        modeRow->Add( new wxStaticText( box, wxID_ANY, _( "Display" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8 );

        wxArrayString modes;
        modes.Add( _( "Normal" ) );
        modes.Add( _( "Mask" ) );
        modes.Add( _( "Dim" ) );

        m_displayMode = new wxChoice( box, wxID_ANY, wxDefaultPosition, wxDefaultSize, modes );
        m_displayMode->SetName( wxS( "FindSimilarDisplayMode" ) );
        m_displayMode->SetToolTip( _( "Normal draws everything as it was.  Mask draws the matches normally and nearly "
                                      "blacks out the rest.  Dim fades the rest.  Shift+C clears it." ) );
        m_displayMode->SetSelection( static_cast<int>( aCapabilities.m_initialDisplayMode ) );

        modeRow->Add( m_displayMode, 0, wxALIGN_CENTER_VERTICAL );
        optionsBox->Add( modeRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8 );
    }

    sizer->Add( optionsBox, 0, wxEXPAND | wxLEFT | wxRIGHT, 10 );

    if( aCapabilities.m_canCreateExpression )
    {
        // Read-only, so that it can be selected and copied into a custom rule
        m_expression = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                       wxTE_READONLY | wxTE_MULTILINE | wxTE_DONTWRAP );
        m_expression->SetName( wxS( "FindSimilarExpression" ) );
        m_expression->SetMinSize( FromDIP( wxSize( -1, 52 ) ) );
        sizer->Add( m_expression, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 10 );
    }

    m_status = new wxStaticText( this, wxID_ANY, wxEmptyString );
    sizer->Add( m_status, 0, wxEXPAND | wxALL, 10 );

    sizer->Add( CreateStdDialogButtonSizer( wxOK | wxAPPLY | wxCANCEL ), 0, wxEXPAND | wxALL, 10 );
    SetSizer( sizer );

    Bind( wxEVT_CHAR_HOOK, &DIALOG_FIND_SIMILAR::onCharHook, this );

    SetupStandardButtons();
    finishDialogSettings();
}


DIALOG_FIND_SIMILAR::~DIALOG_FIND_SIMILAR()
{
}


void DIALOG_FIND_SIMILAR::CycleSelectedRow()
{
    wxDataViewItem item = m_grid->GetSelection();
    int            index = m_model->RowOf( item );

    if( index < 0 )
        return;

    FIND_SIMILAR::MODE& mode = m_criteria.Rows()[index].m_mode;

    switch( mode )
    {
    case FIND_SIMILAR::MODE::ANY: mode = FIND_SIMILAR::MODE::SAME; break;
    case FIND_SIMILAR::MODE::SAME: mode = FIND_SIMILAR::MODE::DIFFERENT; break;
    case FIND_SIMILAR::MODE::DIFFERENT: mode = FIND_SIMILAR::MODE::ANY; break;
    }

    m_model->ItemChanged( item );
}


void DIALOG_FIND_SIMILAR::onCharHook( wxKeyEvent& aEvent )
{
    if( aEvent.GetKeyCode() == WXK_SPACE && FindFocus() == m_grid && aEvent.GetModifiers() == 0 )
    {
        CycleSelectedRow();
        return;
    }

    aEvent.Skip();
}


bool DIALOG_FIND_SIMILAR::TransferDataFromWindow()
{
    s_options.m_zoomMatching = m_zoomMatching->GetValue();
    s_options.m_selectMatched = m_selectMatched->GetValue();
    s_options.m_clearExisting = m_clearExisting->GetValue();
    s_options.m_createExpression = m_createExpression->GetValue();
    s_options.m_openProperties = m_openProperties->GetValue();

    if( m_displayMode )
        s_options.m_displayMode = static_cast<FIND_SIMILAR::DISPLAY_MODE>( m_displayMode->GetSelection() );

    if( m_handler )
    {
        RESULT result = m_handler( m_criteria, s_options );

        if( m_expression )
            m_expression->SetValue( result.m_expression );

        if( !result.m_error.IsEmpty() )
        {
            m_status->SetLabel( result.m_error );
        }
        else
        {
            wxString text = wxString::Format( wxPLURAL( "%d object matched", "%d objects matched", result.m_matched ),
                                              result.m_matched );

            if( !result.m_note.IsEmpty() )
                text += wxS( ". " ) + result.m_note;

            m_status->SetLabel( text );
        }
    }

    return true;
}
