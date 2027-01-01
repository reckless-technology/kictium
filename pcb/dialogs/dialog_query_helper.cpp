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

#include "dialog_query_helper.h"

#include <map>
#include <set>

#include <board.h>
#include <board_design_settings.h>
#include <component_classes/component_class_manager.h>
#include <footprint.h>
#include <netclass.h>
#include <confirm.h>
#include <drc/drc_rule_condition.h>
#include <lset.h>
#include <netinfo.h>
#include <pcb_io/altium/altium_design_rules.h>
#include <pcbexpr_evaluator.h>
#include <project/net_settings.h>
#include <properties/property.h>
#include <properties/property_mgr.h>
#include <reporter.h>
#include <zone.h>

#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/regex.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/treectrl.h>


namespace
{
/// What each function does, for the Description column. A function the table lacks shows its signature only.
const std::map<wxString, wxString>& functionDescriptions()
{
    static const std::map<wxString, wxString> descriptions = {
        { wxS( "existsOnLayer" ), _( "Is the object on the layer" ) },
        { wxS( "isPlated" ), _( "Is the hole plated" ) },
        { wxS( "intersectsCourtyard" ), _( "Does the object touch the courtyard of the footprint" ) },
        { wxS( "intersectsFrontCourtyard" ), _( "Does the object touch the front courtyard of the footprint" ) },
        { wxS( "intersectsBackCourtyard" ), _( "Does the object touch the back courtyard of the footprint" ) },
        { wxS( "intersectsArea" ), _( "Does the object touch the rule area" ) },
        { wxS( "intersectsKeepout" ), _( "Does the object touch the keepout" ) },
        { wxS( "enclosedByArea" ), _( "Is the object entirely inside the rule area" ) },
        { wxS( "isMicroVia" ), _( "Is the via a microvia" ) },
        { wxS( "isBlindVia" ), _( "Is the via a blind via" ) },
        { wxS( "isBuriedVia" ), _( "Is the via a buried via" ) },
        { wxS( "isBlindBuriedVia" ), _( "Is the via blind or buried" ) },
        { wxS( "isStackedVia" ), _( "Is the via stacked on another" ) },
        { wxS( "memberOfGroup" ), _( "Is the object in the group" ) },
        { wxS( "memberOfFootprint" ), _( "Is the object part of the footprint" ) },
        { wxS( "memberOfSheet" ), _( "Is the object on the schematic sheet" ) },
        { wxS( "memberOfSheetOrChildren" ), _( "Is the object on the sheet or one below it" ) },
        { wxS( "fromTo" ), _( "Is the object on the path between two pads" ) },
        { wxS( "isCoupledDiffPair" ), _( "Is the object one of a coupled differential pair" ) },
        { wxS( "inDiffPair" ), _( "Is the object in the differential pair" ) },
        { wxS( "inNetChain" ), _( "Is the object in the net chain" ) },
        { wxS( "hasNetChain" ), _( "Does the object belong to a net chain" ) },
        { wxS( "inNetChainClass" ), _( "Is the object in a net chain of the class" ) },
        { wxS( "getField" ), _( "The value of a field of the footprint" ) },
        { wxS( "hasNetclass" ), _( "Is the object in the net class" ) },
        { wxS( "hasExactNetclass" ), _( "Is the object directly in the net class" ) },
        { wxS( "hasComponentClass" ), _( "Is the object in the component class" ) },
        { wxS( "customProperty" ), _( "The value of a custom property" ) },
        { wxS( "hasCustomProperty" ), _( "Does the object have the custom property" ) },
    };

    return descriptions;
}


/// Where each function is listed
const std::map<wxString, wxString>& functionCategories()
{
    static const std::map<wxString, wxString> categories = {
        { wxS( "existsOnLayer" ), _( "Layer Checks" ) },
        { wxS( "isPlated" ), _( "Attribute Checks" ) },
        { wxS( "isMicroVia" ), _( "Attribute Checks" ) },
        { wxS( "isBlindVia" ), _( "Attribute Checks" ) },
        { wxS( "isBuriedVia" ), _( "Attribute Checks" ) },
        { wxS( "isBlindBuriedVia" ), _( "Attribute Checks" ) },
        { wxS( "isStackedVia" ), _( "Attribute Checks" ) },
        { wxS( "isCoupledDiffPair" ), _( "Attribute Checks" ) },
        { wxS( "hasNetChain" ), _( "Attribute Checks" ) },
        { wxS( "hasCustomProperty" ), _( "Attribute Checks" ) },
        { wxS( "memberOfGroup" ), _( "Membership Checks" ) },
        { wxS( "memberOfFootprint" ), _( "Membership Checks" ) },
        { wxS( "memberOfSheet" ), _( "Membership Checks" ) },
        { wxS( "memberOfSheetOrChildren" ), _( "Membership Checks" ) },
        { wxS( "fromTo" ), _( "Membership Checks" ) },
        { wxS( "inDiffPair" ), _( "Membership Checks" ) },
        { wxS( "inNetChain" ), _( "Membership Checks" ) },
        { wxS( "inNetChainClass" ), _( "Membership Checks" ) },
        { wxS( "hasNetclass" ), _( "Membership Checks" ) },
        { wxS( "hasExactNetclass" ), _( "Membership Checks" ) },
        { wxS( "hasComponentClass" ), _( "Membership Checks" ) },
        { wxS( "getField" ), _( "Parameters" ) },
        { wxS( "customProperty" ), _( "Parameters" ) },
    };

    return categories;
}


wxString stripMarkup( const wxString& aMessage )
{
    static wxRegEx tags( wxS( "<[^>]*>" ), wxRE_ADVANCED );
    wxString       text = aMessage;

    tags.ReplaceAll( &text, wxEmptyString );
    text.Replace( wxS( "&nbsp;" ), wxS( " " ) );
    text.Replace( wxS( "&lt;" ), wxS( "<" ) );
    text.Replace( wxS( "&gt;" ), wxS( ">" ) );
    text.Replace( wxS( "&amp;" ), wxS( "&" ) );

    if( text.StartsWith( wxS( "ERROR: " ) ) )
        text = text.Mid( 7 );

    return text.Trim().Trim( false );
}


/// A name as a string literal: the expression language has no escapes, so the delimiter is one the name lacks
wxString quotedName( const wxString& aName )
{
    wxString delimiter = aName.Contains( wxS( "'" ) ) && !aName.Contains( wxS( "\"" ) ) ? wxS( "\"" ) : wxS( "'" );

    return delimiter + aName + delimiter;
}


/// The index of a category, kept on its tree item
class CATEGORY_DATA : public wxTreeItemData
{
public:
    explicit CATEGORY_DATA( int aIndex ) :
            m_index( aIndex )
    {
    }

    int m_index;
};
} // namespace


DIALOG_QUERY_HELPER::DIALOG_QUERY_HELPER( wxWindow* aParent, BOARD* aBoard, const wxString& aVariable,
                                          const wxString& aQuery ) :
        DIALOG_SHIM( aParent, wxID_ANY, _( "Query Helper" ), wxDefaultPosition, wxSize( 860, 560 ),
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_board( aBoard ),
        m_variable( aVariable )
{
    buildCategories( aBoard );

    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

    mainSizer->Add( new wxStaticText( this, wxID_ANY, _( "Query" ) ), 0, wxLEFT | wxTOP | wxRIGHT, 8 );

    m_query = new wxTextCtrl( this, wxID_ANY, aQuery, wxDefaultPosition, wxSize( -1, 90 ), wxTE_MULTILINE );
    m_query->SetName( wxS( "query" ) );
    mainSizer->Add( m_query, 0, wxEXPAND | wxALL, 8 );

    wxBoxSizer* operators = new wxBoxSizer( wxHORIZONTAL );

    struct OPERATOR
    {
        const wxChar* m_label;
        const wxChar* m_text;
    };

    // A label's ampersand is a mnemonic marker, so the "&&" button's label doubles it
    static const OPERATOR operatorButtons[] = { { wxS( "+" ), wxS( " + " ) },   { wxS( "-" ), wxS( " - " ) },
                                                { wxS( "*" ), wxS( " * " ) },   { wxS( "/" ), wxS( " / " ) },
                                                { wxS( "!" ), wxS( "!" ) },     { wxS( "&&&&" ), wxS( " && " ) },
                                                { wxS( "||" ), wxS( " || " ) }, { wxS( "<" ), wxS( " < " ) },
                                                { wxS( "<=" ), wxS( " <= " ) }, { wxS( ">=" ), wxS( " >= " ) },
                                                { wxS( ">" ), wxS( " > " ) },   { wxS( "!=" ), wxS( " != " ) },
                                                { wxS( "==" ), wxS( " == " ) } };

    for( const OPERATOR& op : operatorButtons )
    {
        wxButton* button =
                new wxButton( this, wxID_ANY, op.m_label, wxDefaultPosition, wxSize( 44, -1 ), wxBU_EXACTFIT );
        wxString text = op.m_text;

        button->Bind( wxEVT_BUTTON,
                      [this, text]( wxCommandEvent& )
                      {
                          insertText( text );
                      } );
        operators->Add( button, 0, wxRIGHT, 4 );
    }

    mainSizer->Add( operators, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8 );

    wxBoxSizer* middle = new wxBoxSizer( wxHORIZONTAL );
    wxBoxSizer* left = new wxBoxSizer( wxVERTICAL );
    wxBoxSizer* right = new wxBoxSizer( wxVERTICAL );

    left->Add( new wxStaticText( this, wxID_ANY, _( "Categories" ) ), 0, wxBOTTOM, 2 );
    m_tree = new wxTreeCtrl( this, wxID_ANY, wxDefaultPosition, wxSize( 220, 240 ),
                             wxTR_HAS_BUTTONS | wxTR_HIDE_ROOT | wxTR_SINGLE );
    left->Add( m_tree, 1, wxEXPAND );

    m_list = new wxListCtrl( this, wxID_ANY, wxDefaultPosition, wxSize( 520, 240 ), wxLC_REPORT | wxLC_SINGLE_SEL );
    m_list->AppendColumn( _( "Name" ), wxLIST_FORMAT_LEFT, 230 );
    m_list->AppendColumn( _( "Description" ), wxLIST_FORMAT_LEFT, 270 );
    right->Add( new wxStaticText( this, wxID_ANY, _( "Name and description" ) ), 0, wxBOTTOM, 2 );
    right->Add( m_list, 1, wxEXPAND );

    wxBoxSizer* maskRow = new wxBoxSizer( wxHORIZONTAL );

    maskRow->Add( new wxStaticText( this, wxID_ANY, _( "Mask" ) ), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6 );
    m_mask = new wxTextCtrl( this, wxID_ANY );
    m_mask->SetName( wxS( "mask" ) );
    m_mask->SetToolTip( _( "Show only the names that contain this text" ) );
    maskRow->Add( m_mask, 1, wxEXPAND );
    right->Add( maskRow, 0, wxEXPAND | wxTOP, 6 );

    middle->Add( left, 0, wxEXPAND | wxRIGHT, 8 );
    middle->Add( right, 1, wxEXPAND );
    mainSizer->Add( middle, 1, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    wxBoxSizer* bottom = new wxBoxSizer( wxHORIZONTAL );

    wxButton* convert = new wxButton( this, wxID_ANY, _( "Convert Altium Query..." ) );
    convert->SetToolTip( _( "Translate a query written in Altium's language into this one" ) );
    convert->Bind( wxEVT_BUTTON,
                   [this]( wxCommandEvent& )
                   {
                       onConvertAltium();
                   } );
    bottom->Add( convert, 0, wxRIGHT, 6 );

    wxButton* check = new wxButton( this, wxID_ANY, _( "Check Syntax" ) );
    check->Bind( wxEVT_BUTTON,
                 [this]( wxCommandEvent& )
                 {
                     onCheckSyntax();
                 } );
    bottom->Add( check, 0, wxRIGHT, 6 );

    bottom->AddStretchSpacer( 1 );

    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();

    buttons->AddButton( new wxButton( this, wxID_OK ) );
    buttons->AddButton( new wxButton( this, wxID_CANCEL ) );
    buttons->Realize();
    bottom->Add( buttons, 0, wxALIGN_CENTER_VERTICAL );
    mainSizer->Add( bottom, 0, wxEXPAND | wxALL, 8 );

    SetSizer( mainSizer );

    // The tree: two roots, as captured, with the categories under them
    wxTreeItemId root = m_tree->AddRoot( wxEmptyString );
    wxTreeItemId functionsRoot = m_tree->AppendItem( root, _( "PCB Functions" ) );
    wxTreeItemId objectsRoot = m_tree->AppendItem( root, _( "PCB Object Lists" ) );
    wxTreeItemId firstItem;

    for( size_t i = 0; i < m_categories.size(); ++i )
    {
        wxTreeItemId item = m_tree->AppendItem( m_categories[i].m_isObjectList ? objectsRoot : functionsRoot,
                                                m_categories[i].m_label, -1, -1, new CATEGORY_DATA( (int) i ) );

        if( !firstItem.IsOk() )
            firstItem = item;
    }

    m_tree->ExpandAll();

    m_tree->Bind( wxEVT_TREE_SEL_CHANGED, &DIALOG_QUERY_HELPER::onCategory, this );
    m_list->Bind( wxEVT_LIST_ITEM_ACTIVATED, &DIALOG_QUERY_HELPER::onEntryActivated, this );
    m_mask->Bind( wxEVT_TEXT,
                  [this]( wxCommandEvent& )
                  {
                      showCategory();
                  } );

    if( firstItem.IsOk() )
        m_tree->SelectItem( firstItem );

    SetupStandardButtons();
    SetInitialFocus( m_query );
    finishDialogSettings();
    Centre();
}


void DIALOG_QUERY_HELPER::buildCategories( BOARD* aBoard )
{
    auto category = [this]( const wxString& aLabel, bool aIsObjectList ) -> CATEGORY&
    {
        for( CATEGORY& existing : m_categories )
        {
            if( existing.m_label == aLabel && existing.m_isObjectList == aIsObjectList )
                return existing;
        }

        m_categories.push_back( { aLabel, aIsObjectList, {} } );
        return m_categories.back();
    };

    // Functions, from the registry the rules text editor completes from
    const std::map<wxString, wxString>& descriptions = functionDescriptions();
    const std::map<wxString, wxString>& placement = functionCategories();

    std::map<wxString, std::vector<ENTRY>> functionsByCategory;

    for( const wxString& signature : PCBEXPR_BUILTIN_FUNCTIONS::Instance().GetSignatures() )
    {
        if( signature.Contains( wxS( "DEPRECATED" ) ) )
            continue;

        wxString name = signature.BeforeFirst( '(' );
        wxString arguments = signature.AfterFirst( '(' ).BeforeLast( ')' );
        wxString call = name + wxS( "(" );

        // 'x','y' becomes ('','')
        if( !arguments.IsEmpty() )
        {
            for( int i = 0; i < arguments.Freq( ',' ) + 1; ++i )
                call += wxString( i ? wxS( "," ) : wxS( "" ) ) + wxS( "''" );
        }

        call += wxS( ")" );

        auto     where = placement.find( name );
        auto     what = descriptions.find( name );
        wxString categoryLabel;

        if( where != placement.end() )
            categoryLabel = where->second;
        else
            categoryLabel = _( "Geometry Checks" );

        functionsByCategory[categoryLabel].push_back(
                { signature, what != descriptions.end() ? what->second : wxString(), m_variable + wxS( "." ) + call } );
    }

    for( const wxString& label : { _( "Membership Checks" ), _( "Attribute Checks" ), _( "Layer Checks" ),
                                   _( "Geometry Checks" ), _( "Parameters" ) } )
    {
        auto found = functionsByCategory.find( label );

        if( found != functionsByCategory.end() )
            category( label, false ).m_entries = found->second;
    }

    // Fields: every property the engine lets a rule read, as the text editor lists them
    PROPERTY_MANAGER&  propertyManager = PROPERTY_MANAGER::Instance();
    std::set<wxString> fieldNames;

    for( const PROPERTY_MANAGER::CLASS_INFO& cls : propertyManager.GetAllClasses() )
    {
        for( PROPERTY_BASE* property : propertyManager.GetProperties( cls.type ) )
        {
            if( property->IsHiddenFromRulesEditor() )
                continue;

            wxString name( property->Name() );

            name = PCBEXPR_VAR_REF::ExpressionName( name );
            fieldNames.insert( name );
        }
    }

    CATEGORY& fields = category( _( "Fields" ), false );

    for( const wxString& name : fieldNames )
        fields.m_entries.push_back( { name, _( "A property of the object" ), m_variable + wxS( "." ) + name } );

    // Object lists, from the board
    if( aBoard )
    {
        std::set<wxString> names;

        for( NETINFO_ITEM* net : aBoard->GetNetInfo() )
        {
            if( net->GetNetCode() > 0 && !net->GetNetname().IsEmpty() )
                names.insert( net->GetNetname() );
        }

        for( const wxString& name : names )
            category( _( "Nets" ), true ).m_entries.push_back( { name, _( "Net" ), quotedName( name ) } );

        names.clear();

        if( std::shared_ptr<NET_SETTINGS> settings = aBoard->GetDesignSettings().m_NetSettings )
        {
            names.insert( settings->GetDefaultNetclass()->GetName() );

            for( const auto& [name, netClass] : settings->GetNetclasses() )
                names.insert( name );
        }

        for( const wxString& name : names )
            category( _( "Net Classes" ), true ).m_entries.push_back( { name, _( "Net class" ), quotedName( name ) } );

        names.clear();

        for( const wxString& name : aBoard->GetComponentClassManager().GetClassNames() )
            names.insert( name );

        for( const wxString& name : names )
        {
            category( _( "Component Classes" ), true )
                    .m_entries.push_back( { name, _( "Component class" ), quotedName( name ) } );
        }

        CATEGORY& layers = category( _( "Layers" ), true );

        for( PCB_LAYER_ID layer : aBoard->GetEnabledLayers().UIOrder() )
        {
            layers.m_entries.push_back(
                    { LSET::Name( layer ), aBoard->GetLayerName( layer ), quotedName( LSET::Name( layer ) ) } );
        }

        names.clear();

        for( ZONE* zone : aBoard->Zones() )
        {
            if( zone->GetIsRuleArea() && !zone->GetZoneName().IsEmpty() )
                names.insert( zone->GetZoneName() );
        }

        for( const wxString& name : names )
            category( _( "Rule Areas" ), true ).m_entries.push_back( { name, _( "Rule area" ), quotedName( name ) } );

        names.clear();

        for( FOOTPRINT* footprint : aBoard->Footprints() )
            names.insert( footprint->GetReference() );

        for( const wxString& name : names )
            category( _( "Components" ), true ).m_entries.push_back( { name, _( "Reference" ), quotedName( name ) } );
    }
}


void DIALOG_QUERY_HELPER::onCategory( wxTreeEvent& aEvent )
{
    m_selectedCategory = -1;

    if( CATEGORY_DATA* data = dynamic_cast<CATEGORY_DATA*>( m_tree->GetItemData( aEvent.GetItem() ) ) )
        m_selectedCategory = data->m_index;

    showCategory();
}


void DIALOG_QUERY_HELPER::showCategory()
{
    m_list->DeleteAllItems();
    m_shown.clear();

    if( m_selectedCategory < 0 )
        return;

    wxString mask = m_mask->GetValue().Lower();

    for( const ENTRY& entry : m_categories[m_selectedCategory].m_entries )
    {
        if( !mask.IsEmpty() && !entry.m_name.Lower().Contains( mask ) )
            continue;

        long row = m_list->InsertItem( m_list->GetItemCount(), entry.m_name );

        m_list->SetItem( row, 1, entry.m_description );
        m_shown.push_back( &entry );
    }
}


void DIALOG_QUERY_HELPER::onEntryActivated( wxListEvent& aEvent )
{
    long row = aEvent.GetIndex();

    if( row >= 0 && row < (long) m_shown.size() )
        insertText( m_shown[row]->m_insertText );
}


void DIALOG_QUERY_HELPER::insertText( const wxString& aText )
{
    long start = m_query->GetInsertionPoint();

    m_query->WriteText( aText );

    // Leave the caret between the first pair of quotes, where the name goes
    int quotes = aText.Find( wxS( "''" ) );

    if( quotes != wxNOT_FOUND )
        m_query->SetInsertionPoint( start + quotes + 1 );

    m_query->SetFocus();
}


wxString DIALOG_QUERY_HELPER::GetQuery() const
{
    return m_query->GetValue();
}


bool DIALOG_QUERY_HELPER::CheckSyntax( const wxString& aQuery, wxString& aError )
{
    aError.Clear();

    if( wxString( aQuery ).Trim().Trim( false ).IsEmpty() )
        return true;

    WX_STRING_REPORTER reporter;
    DRC_RULE_CONDITION condition( aQuery );

    if( condition.Compile( &reporter ) )
        return true;

    aError = stripMarkup( reporter.GetMessages() );

    if( aError.IsEmpty() )
        aError = _( "The query does not compile." );

    return false;
}


void DIALOG_QUERY_HELPER::onCheckSyntax()
{
    wxString error;

    if( CheckSyntax( GetQuery(), error ) )
        DisplayInfoMessage( this, _( "The query compiles." ) );
    else
        DisplayErrorMessage( this, error );
}


bool DIALOG_QUERY_HELPER::TransferDataFromWindow()
{
    wxString error;

    if( CheckSyntax( GetQuery(), error ) )
        return true;

    DisplayErrorMessage( this, error );
    return false;
}


void DIALOG_QUERY_HELPER::onConvertAltium()
{
    wxTextEntryDialog entry( this, _( "Paste an Altium query, for example InNetClass('HV') And IsVia" ),
                             _( "Convert Altium Query" ), wxEmptyString, wxOK | wxCANCEL | wxTE_MULTILINE );

    if( entry.ShowModal() != wxID_OK )
        return;

    ALTIUM_RULES_BOARD_CONTEXT context;

    if( m_board )
        context = ALTIUM_RULES_BOARD_CONTEXT::FromBoard( *m_board );

    ALTIUM_QUERY_CONVERSION result = ALTIUM_DESIGN_RULES::ConvertQuery( entry.GetValue(), m_variable, context );

    switch( result.m_Status )
    {
    case ALTIUM_QUERY_CONVERSION::STATUS::CONVERTED:
        m_query->SetValue( result.m_Expression );

        if( !result.m_Message.IsEmpty() )
            DisplayInfoMessage( this, result.m_Message );

        break;

    case ALTIUM_QUERY_CONVERSION::STATUS::ALWAYS:
        m_query->Clear();
        DisplayInfoMessage( this, result.m_Message );
        break;

    case ALTIUM_QUERY_CONVERSION::STATUS::NEVER:
    case ALTIUM_QUERY_CONVERSION::STATUS::UNSUPPORTED: DisplayErrorMessage( this, result.m_Message ); break;
    }
}
