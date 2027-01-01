/*
 * This program source code file is part of KICAD, a free EDA CAD application.
 *
 * Copyright (C) 2020-2023 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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

#include "properties_panel.h"
#include <bitmaps.h>
#include <tool/selection.h>
#include <eda_draw_frame.h>
#include <eda_item.h>
#include <i18n_utility.h>
#include <import_export.h>
#include <key_router.h>
#include <macros.h>
#include <pgm_base.h>
#include <properties/pg_cell_renderer.h>
#include <properties/pg_properties.h>
#include <properties/property.h>
#include <properties/property_mgr.h>
#include <widgets/bitmap_button.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <set>

#include <wx/app.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/debug.h>
#include <wx/settings.h>
#include <wx/stattext.h>
#include <wx/propgrid/advprops.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/propgriddefs.h>
#include <wx/propgrid/propgridpagestate.h>
#include <wx/menu.h>
#include <wx/utils.h>


// This is provided by wx >3.3.0
#if !wxCHECK_VERSION( 3, 3, 0 )
extern APIIMPORT wxPGGlobalVarsClass* wxPGGlobalVars;
#endif


class PROPERTIES_PANEL_GRID : public wxPropertyGrid
{
public:
    PROPERTIES_PANEL_GRID( wxWindow* aParent ) :
            wxPropertyGrid( aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxPG_DEFAULT_STYLE | wxPG_TOOLTIPS )
    {
    }

    void ScrollWindow( int aDx, int aDy, const wxRect* aRect = nullptr ) override
    {
        wxPropertyGrid::ScrollWindow( aDx, aDy, aRect );

        if( PROPERTIES_PANEL* panel = static_cast<PROPERTIES_PANEL*>( GetParent() ) )
            panel->positionCategoryButtons();
    }

    PROPERTIES_PANEL* panel() const { return static_cast<PROPERTIES_PANEL*>( GetParent() ); }

    /// True while a wxPropertyGrid event (e.g. right-click) is being processed.
    bool IsProcessingWxPGEvent() const { return m_processedEvent != nullptr; }

    /**
     * @return the splitter position at which every shown row's label is drawn whole: the margin, the row's
     *         indent under its category, the label and the space the grid leaves on each side of it
     */
    int LabelColumnFitPosition()
    {
        int widest = 0;

        for( wxPropertyGridIterator it = GetIterator( wxPG_ITERATE_NORMAL ); !it.AtEnd(); ++it )
        {
            wxPGProperty* property = *it;

            if( property->IsCategory() || property->HasFlag( PG_PROP_HIDDEN ) )
                continue;

            // A full-width row's label is not drawn: its control covers the row
            if( const DOCUMENT_PROPERTY* row = panel()->FindDocumentProperty( property->GetName() );
                row && row->IsFullWidth() )
            {
                continue;
            }

            // The grid's own measure of this row's label cell: the label, the space the grid leaves on each side of
            // it (wxPG_XBEFORETEXT, which wxWidgets 3.3 keeps in a private header) and one subgroup margin per level
            // of depth. A row directly under a category is drawn with no subgroup margin, so one comes off.
            int width = GetState()->GetColumnFullWidth( property, 0 ) - m_subgroup_extramargin;

            widest = std::max( widest, width );
        }

        return widest > 0 ? GetMarginWidth() + widest : 0;
    }

#if wxUSE_STATUSBAR
    wxStatusBar* GetStatusBar() override { return nullptr; }
#endif
};


PROPERTIES_PANEL::PROPERTIES_PANEL( wxWindow* aParent, EDA_BASE_FRAME* aFrame ) :
        wxPanel( aParent ),
        m_SuppressGridChangeEvents( 0 ),
        m_frame( aFrame ),
        m_splitter_key_proportion( -1 ),
        m_deferredRebuildTimer( this )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );

#if !wxCHECK_VERSION( 3, 3, 0 )
    // on some platforms wxPGGlobalVars is initialized automatically,
    // but others need an explicit init
    if( !wxPGGlobalVars )
        wxPGInitResourceModule();
#endif

    // See https://gitlab.com/kicad/code/kicad/-/issues/12297
    // and https://github.com/wxWidgets/wxWidgets/issues/11787
    if( wxPGGlobalVars->m_mapEditorClasses.empty() )
    {
        wxPGEditor_TextCtrl = nullptr;
        wxPGEditor_Choice = nullptr;
        wxPGEditor_ComboBox = nullptr;
        wxPGEditor_TextCtrlAndButton = nullptr;
        wxPGEditor_CheckBox = nullptr;
        wxPGEditor_ChoiceAndButton = nullptr;
        wxPGEditor_SpinCtrl = nullptr;
        wxPGEditor_DatePickerCtrl = nullptr;
    }

    if( !Pgm().m_PropertyGridInitialized )
    {
        delete wxPGGlobalVars->m_defaultRenderer;
        wxPGGlobalVars->m_defaultRenderer = new PG_CELL_RENDERER();
        Pgm().m_PropertyGridInitialized = true;
    }

    m_caption = new wxStaticText( this, wxID_ANY, _( "No objects selected" ) );
    mainSizer->Add( m_caption, 0, wxALL | wxEXPAND, 5 );

    m_grid = new PROPERTIES_PANEL_GRID( this );
    m_grid->SetUnspecifiedValueAppearance( wxPGCell( PG_MIXED_VALUE_TEXT ) );

#if wxCHECK_VERSION( 3, 3, 0 )
    m_grid->SetValidationFailureBehavior( wxPGVFBFlags::StayInProperty );
#else
    m_grid->SetValidationFailureBehavior( wxPG_VFB_STAY_IN_PROPERTY );
#endif

#if wxCHECK_VERSION( 3, 3, 0 )
    m_grid->AddActionTrigger( wxPGKeyboardAction::NextProperty, WXK_RETURN );
    m_grid->AddActionTrigger( wxPGKeyboardAction::NextProperty, WXK_NUMPAD_ENTER );
    m_grid->AddActionTrigger( wxPGKeyboardAction::NextProperty, WXK_DOWN );
    m_grid->AddActionTrigger( wxPGKeyboardAction::PrevProperty, WXK_UP );
    m_grid->AddActionTrigger( wxPGKeyboardAction::Edit, WXK_SPACE );
#else
    m_grid->AddActionTrigger( wxPG_ACTION_NEXT_PROPERTY, WXK_RETURN );
    m_grid->AddActionTrigger( wxPG_ACTION_NEXT_PROPERTY, WXK_NUMPAD_ENTER );
    m_grid->AddActionTrigger( wxPG_ACTION_NEXT_PROPERTY, WXK_DOWN );
    m_grid->AddActionTrigger( wxPG_ACTION_PREV_PROPERTY, WXK_UP );
    m_grid->AddActionTrigger( wxPG_ACTION_EDIT, WXK_SPACE );
#endif

    m_grid->DedicateKey( WXK_RETURN );
    m_grid->DedicateKey( WXK_NUMPAD_ENTER );
    m_grid->DedicateKey( WXK_DOWN );
    m_grid->DedicateKey( WXK_UP );
    mainSizer->Add( m_grid, 1, wxEXPAND, 5 );

    // The document mode: its rows in the grid, and its table below them (#920)
    m_documentRowsView = std::make_unique<DOCUMENT_ROWS_VIEW>(
            this, mainSizer, m_grid, m_frame,
            [this]()
            {
                RefreshDocumentProperties();
            },
            [this]()
            {
                Layout();
            } );

    m_grid->SetCellDisabledTextColour( wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );

#ifdef __WXGTK__
    // Needed for dark mode, on wx 3.0 at least.
    m_grid->SetCaptionTextColour( wxSystemSettings::GetColour( wxSYS_COLOUR_CAPTIONTEXT ) );
#endif

    SetFont( KIUI::GetDockedPaneFont( this ) );

    SetSizer( mainSizer );
    Layout();

    m_grid->CenterSplitter();

    // Actual edits are allowed or vetoed per-property based on whether or not it's
    // something where the label/key should be editable (user fields, custom properties, ...)
    m_grid->MakeColumnEditable( 0 );

    Bind( wxEVT_PG_ITEM_EXPANDED,
          [&]( wxPropertyGridEvent& )
          {
              positionCategoryButtons();
          } );

    Bind( wxEVT_PG_ITEM_COLLAPSED,
          [&]( wxPropertyGridEvent& )
          {
              positionCategoryButtons();
          } );

    // The keys that move through the grid's rows land on a full-width row's control, which then has the keys
    Bind( wxEVT_PG_SELECTED,
          [this]( wxPropertyGridEvent& aEvent )
          {
              m_documentRowsView->OnRowSelected( aEvent.GetProperty() );
              aEvent.Skip();
          } );

    Bind( wxEVT_PG_LABEL_EDIT_BEGIN, &PROPERTIES_PANEL::onLabelEditBegin, this );
    Bind( wxEVT_PG_LABEL_EDIT_ENDING, &PROPERTIES_PANEL::onLabelEditEnding, this );
    Bind( wxEVT_PG_RIGHT_CLICK, &PROPERTIES_PANEL::onRightClick, this );

    Connect( wxEVT_CHAR_HOOK, wxKeyEventHandler( PROPERTIES_PANEL::onCharHook ), nullptr, this );

    // wxPropertyGrid hard-codes Tab to focus the current editor and then navigate out of the grid, so it never steps
    // between properties
    if( EDA_DRAW_FRAME* drawFrame = dynamic_cast<EDA_DRAW_FRAME*>( m_frame ) )
    {
        drawFrame->AddKeyClaim(
                this,
                [this]( const KEY_PRESS& aKey, const FOCUS_FACTS& )
                {
                    return doesClaimKey( aKey );
                },
                [this]( const KEY_PRESS& aKey )
                {
                    stepRow( !aKey.isShiftDown );
                } );
    }

    // The panel routes the grid's change events itself, so a subclass's handlers see only a selection's edits (#921)
    Connect( wxEVT_PG_CHANGED, wxPropertyGridEventHandler( PROPERTIES_PANEL::onGridValueChanged ), nullptr, this );
    Connect( wxEVT_PG_CHANGING, wxPropertyGridEventHandler( PROPERTIES_PANEL::onGridValueChanging ), nullptr, this );
    Connect( wxEVT_SHOW, wxShowEventHandler( PROPERTIES_PANEL::onShow ), nullptr, this );

    Bind( wxEVT_PG_COL_END_DRAG,
          [&]( wxPropertyGridEvent& )
          {
              // A fitted label column is not the user's choice of proportion, to keep for the other rows
              if( !m_documentRowsView->IsShown() || !doesFitShownLabelColumn() )
                  m_splitter_key_proportion = static_cast<float>( m_grid->GetSplitterPosition() ) / m_grid->GetSize().x;

              positionCategoryButtons();
          } );

    Bind( wxEVT_SIZE,
          [&]( wxSizeEvent& aEvent )
          {
              CallAfter(
                      [this]()
                      {
                          RecalculateSplitterPos();
                          positionCategoryButtons();
                      } );
              aEvent.Skip();
          } );

    m_frame->Bind( EDA_LANG_CHANGED, &PROPERTIES_PANEL::OnLanguageChanged, this );

    Bind(
            wxEVT_TIMER,
            [this]( wxTimerEvent& )
            {
                // The selection may have changed or lost items since the deferral
                UpdateData();
            },
            m_deferredRebuildTimer.GetId() );

    // With nothing selected the rows mirror settings that other parts of the editor change (the grid box, the
    // Selection Filter pane, a dialog), so each idle pass re-reads them.  This is cheap: the rows are a few dozen
    // getters, and the row text of the board summary is not read on idle.  Not on wxEVT_UPDATE_UI: that is left
    // out of an idle pass which follows the last one too closely, and if nothing else happens no other pass comes,
    // so the rows would keep what they showed (#1263).
    Bind( wxEVT_IDLE,
          [this]( wxIdleEvent& aEvent )
          {
              if( m_documentRowsView->IsShown() && m_SuppressGridChangeEvents == 0 && IsShownOnScreen() )
                  RefreshDocumentProperties( false );

              aEvent.Skip();
          } );
}


PROPERTIES_PANEL::~PROPERTIES_PANEL()
{
    m_frame->Unbind( EDA_LANG_CHANGED, &PROPERTIES_PANEL::OnLanguageChanged, this );
}


void PROPERTIES_PANEL::OnLanguageChanged( wxCommandEvent& aEvent )
{
    if( m_grid->IsEditorFocused() )
        m_grid->CommitChangesFromEditor();

    m_grid->Clear();
    m_displayed.clear(); // no ownership of pointers

    UpdateData();

    aEvent.Skip();
}


namespace
{
/**
 * The plural of an object kind's friendly name ("Footprint" becomes "Footprints").
 *
 * English only: a translation supplies its own whole header through the format string.
 */
wxString pluralOfKindName( const wxString& aKind )
{
    if( aKind.EndsWith( wxS( "s" ) ) || aKind.EndsWith( wxS( "x" ) ) || aKind.EndsWith( wxS( "ch" ) )
        || aKind.EndsWith( wxS( "sh" ) ) )
    {
        return aKind + wxS( "es" );
    }

    static const wxString vowels = wxS( "aeiou" );

    if( aKind.EndsWith( wxS( "y" ) ) && aKind.length() > 1 && !vowels.Contains( aKind[aKind.length() - 2] ) )
        return aKind.Left( aKind.length() - 1 ) + wxS( "ies" );

    return aKind + wxS( "s" );
}


/**
 * True for a property that names one object (a reference, a pad number): each selected object has its own, so a
 * selection shows one of them and cannot write the same to all.
 */
bool isObjectIdentifier( const PROPERTY_BASE* aProperty )
{
    static const std::set<wxString> identifiers = { _HKI( "Reference" ), _HKI( "Pad Number" ) };

    return identifiers.count( aProperty->Name() ) > 0;
}
} // namespace


SUPPRESS_GRID_CHANGED_EVENTS::SUPPRESS_GRID_CHANGED_EVENTS( PROPERTIES_PANEL* aPanel ) :
        m_panel( aPanel )
{
    m_panel->m_SuppressGridChangeEvents++;
}


SUPPRESS_GRID_CHANGED_EVENTS::~SUPPRESS_GRID_CHANGED_EVENTS()
{
    m_panel->m_SuppressGridChangeEvents--;
}


bool PROPERTIES_PANEL::rebuildDocumentProperties( bool aIncludeInfo )
{
    DOCUMENT_PROPERTIES rows = shownDocumentRows();

    if( rows.empty() )
        return false;

    bool sameShape =
            m_documentRowsView->IsShown() && DOCUMENT_ROWS_VIEW::HasSameShape( rows, m_documentRowsView->Rows() );

    // Same message as the selection's rebuild: wxPG keeps the old rows while one of its own events is processed
    if( !sameShape && static_cast<PROPERTIES_PANEL_GRID*>( m_grid )->IsProcessingWxPGEvent() )
    {
        m_deferredRebuildTimer.StartOnce( 1 );
        return true;
    }

    // A new shape is a new set of keys; the unit tests over each editor's rows are the real check
    wxASSERT_MSG( sameShape || FirstDuplicateDocumentKey( rows ).IsEmpty(),
                  wxS( "Two document rows share the key " ) + FirstDuplicateDocumentKey( rows ) );

    m_caption->SetLabel( shownDocumentTitle() );

    SUPPRESS_GRID_CHANGED_EVENTS raii( this );

    if( sameShape )
    {
        // A row shown or hidden may be the one with the longest label, and moves the rows below it
        if( m_documentRowsView->Update( std::move( rows ), aIncludeInfo ) )
        {
            RecalculateSplitterPos();
            m_documentRowsView->PositionRowControls();
        }

        if( aIncludeInfo )
            m_documentRowsView->ShowTable( shownDocumentTable() );

        return true;
    }

    if( m_grid->IsEditorFocused() )
        m_grid->CommitChangesFromEditor();

    m_displayed.clear();
    m_documentRowsView->Build( std::move( rows ) );

    RecalculateSplitterPos();
    m_grid->RefreshGrid();
    m_documentRowsView->ShowTable( shownDocumentTable() );
    m_documentRowsView->PositionRowControls();
    return true;
}


DOCUMENT_PROPERTIES PROPERTIES_PANEL::shownDocumentRows()
{
    // Built again at each refresh, so a paused placement's choices follow the document (#906)
    return IsShowingPlacementProperties() ? m_placementRows() : documentProperties();
}


wxString PROPERTIES_PANEL::shownDocumentTitle()
{
    return IsShowingPlacementProperties() ? m_placementTitle : documentTitle();
}


DOCUMENT_TABLE PROPERTIES_PANEL::shownDocumentTable()
{
    return IsShowingPlacementProperties() ? m_placementTable : documentTable();
}


bool PROPERTIES_PANEL::doesFitShownLabelColumn() const
{
    // A placement's labels are shown whole, with the values given the rest: a paused pour's labels are long
    return IsShowingPlacementProperties() || doesFitLabelColumn();
}


void PROPERTIES_PANEL::ShowPlacementProperties( const wxString& aTitle, PLACEMENT_ROWS aRows, DOCUMENT_TABLE aTable )
{
    m_placementTitle = aTitle;
    m_placementRows = std::move( aRows );
    m_placementTable = std::move( aTable );
    UpdateData();
}


void PROPERTIES_PANEL::HidePlacementProperties()
{
    if( !IsShowingPlacementProperties() )
        return;

    m_placementRows = nullptr;
    m_placementTable = {};
    UpdateData();
}


void PROPERTIES_PANEL::onGridValueChanging( wxPropertyGridEvent& aEvent )
{
    // A document row has nothing to validate as it changes: a length that does not parse is refused when applied
    if( m_documentRowsView->IsShown() )
        return;

    valueChanging( aEvent );
}


void PROPERTIES_PANEL::onGridValueChanged( wxPropertyGridEvent& aEvent )
{
    if( !m_documentRowsView->IsShown() )
    {
        valueChanged( aEvent );
        return;
    }

    // A change the panel makes to its own rows is not an edit
    if( m_SuppressGridChangeEvents > 0 )
        return;

    m_documentRowsView->ApplyEdit( aEvent );
}


void PROPERTIES_PANEL::RefreshDocumentProperties( bool aIncludeInfo )
{
    if( m_documentRowsView->IsShown() )
        rebuildDocumentProperties( aIncludeInfo );
}


void PROPERTIES_PANEL::rebuildProperties( const SELECTION& aSelection )
{
    SUPPRESS_GRID_CHANGED_EVENTS raii( this );

    // wxPG defers property deletion while one of its events is being processed
    // (m_processedEvent != nullptr), and wxPropertyGridPageState::DoClear() then
    // leaves the old rows in place; re-appending the new set on top of them
    // duplicates every row.  This happens when e.g. the context menu (opened from
    // a grid right-click) removes a property.  Re-run once the event has unwound.
    if( static_cast<PROPERTIES_PANEL_GRID*>( m_grid )->IsProcessingWxPGEvent() )
    {
        hideCategoryButtons();
        m_deferredRebuildTimer.StartOnce( 1 );
        return;
    }

    m_deferredRebuildTimer.Stop();

    auto reset = [&]()
    {
        if( m_grid->IsEditorFocused() )
            m_grid->CommitChangesFromEditor();

        m_documentRowsView->ClearRowControls();
        m_grid->Clear();
        m_displayed.clear();
        m_documentRowsView->HideTable();
    };

    if( aSelection.Empty() )
    {
        hideCategoryButtons();

        // Altium's Properties panel is never empty: with nothing selected it shows the document's own properties
        if( rebuildDocumentProperties() )
            return;

        m_caption->SetLabel( _( "No objects selected" ) );
        reset();
        m_documentRowsView->Leave();
        return;
    }

    if( m_documentRowsView->IsShown() )
    {
        // Leaving the document rows: the selection's rows are built from an empty grid
        reset();
        m_documentRowsView->Leave();
    }

    if( aSelection.Size() == 1 )
    {
        m_caption->SetLabel( aSelection.Front()->GetFriendlyName() );
    }

    // Get all the selected types
    std::set<TYPE_ID> types;

    for( EDA_ITEM* item : aSelection )
        types.insert( TYPE_HASH( *item ) );

    if( aSelection.Size() > 1 )
    {
        if( types.size() == 1 )
        {
            // The kind and how many more are selected with it, as Altium's header does
            wxString kind = aSelection.Front()->GetFriendlyName();

            m_caption->SetLabel( wxString::Format( _( "%s / %s (and %d more)" ), kind, pluralOfKindName( kind ),
                                                   aSelection.Size() - 1 ) );
        }
        else
        {
            m_caption->SetLabel( wxString::Format( _( "%d objects selected" ), aSelection.Size() ) );
        }
    }

    wxCHECK( !types.empty(), /* void */ ); // already guarded above, but Coverity doesn't know that

    PROPERTY_MANAGER&                  propMgr = PROPERTY_MANAGER::Instance();
    std::map<wxString, PROPERTY_BASE*> commonProps;
    const std::vector<PROPERTY_BASE*>& allProperties = propMgr.GetProperties( *types.begin() );

    for( PROPERTY_BASE* property : allProperties )
        commonProps.emplace( property->Name(), property );

    std::map<wxString, int> displayOrder;
    for( const auto& entry : propMgr.GetDisplayOrder( *types.begin() ) )
        displayOrder.emplace( entry.first->Name(), entry.second );

    std::vector<wxString> groupDisplayOrder = propMgr.GetGroupDisplayOrder( *types.begin() );
    std::set<wxString>    groups( groupDisplayOrder.begin(), groupDisplayOrder.end() );

    // Get all possible properties
    for( auto itType = std::next( types.begin() ); itType != types.end(); ++itType )
    {
        TYPE_ID type = *itType;

        for( const wxString& group : propMgr.GetGroupDisplayOrder( type ) )
        {
            if( !groups.count( group ) )
            {
                groupDisplayOrder.emplace_back( group );
                groups.insert( group );
            }
        }

        for( auto it = commonProps.begin(); it != commonProps.end(); )
        {
            if( PROPERTY_BASE* prop = propMgr.GetProperty( type, it->first ) )
            {
                // A dummy property won't have the enum values, etc., so replace them with a "real" property
                if( it->second->IgnoreValue() )
                    it->second = prop;

                ++it;
            }
            else
            {
                it = commonProps.erase( it );
            }
        }
    }

    std::vector<const INSPECTABLE*> inspectables( aSelection.begin(), aSelection.end() );

    for( PROPERTY_BASE* prop : propMgr.GetCommonDynamicProperties( inspectables ) )
    {
        if( commonProps.contains( prop->Name() ) )
            continue;

        commonProps.emplace( prop->Name(), prop );

        auto maxOrderIt = std::ranges::max_element( displayOrder,
                                                    []( const auto& aL, const auto& aR )
                                                    {
                                                        return aL.second < aR.second;
                                                    } );
        int  nextOrder = maxOrderIt == displayOrder.end() ? 0 : maxOrderIt->second + 1;
        displayOrder.emplace( prop->Name(), nextOrder );

        if( const wxString& dynGroup = prop->Group(); !dynGroup.IsEmpty() && !groups.contains( dynGroup ) )
        {
            groupDisplayOrder.emplace_back( dynGroup );
            groups.insert( dynGroup );
        }
    }

    // Always show the Custom Properties group, even when it has no members, because it has the
    // clearest path to add a custom property (the custom "+" button)
    if( !groups.contains( _HKI( "Custom Properties" ) ) )
    {
        groupDisplayOrder.emplace_back( _HKI( "Custom Properties" ) );
        groups.insert( _HKI( "Custom Properties" ) );
    }

    // Show category groups that have an action button if they are forced
    // (e.g. we show "add custom property" even when no custom properties exist)
    for( const CATEGORY_BUTTON& entry : m_categoryButtons )
    {
        if( !entry.forceCategory || groups.contains( entry.groupKey ) )
            continue;

        if( entry.enableFunc && !entry.enableFunc() )
            continue;

        groupDisplayOrder.emplace_back( entry.groupKey );
        groups.insert( entry.groupKey );
    }

    bool isLibraryEditor = m_frame->IsType( FRAME_FOOTPRINT_EDITOR ) || m_frame->IsType( FRAME_SCH_SYMBOL_EDITOR );

    bool isDesignEditor = m_frame->IsType( FRAME_PCB_EDITOR ) || m_frame->IsType( FRAME_SCH );

    std::set<wxString> availableProps;

    // Find a set of properties that is common to all selected items
    for( auto& [name, property] : commonProps )
    {
        if( property->IsHiddenFromPropertiesManager() )
            continue;

        if( isLibraryEditor && property->IsHiddenFromLibraryEditors() )
            continue;

        if( isDesignEditor && property->IsHiddenFromDesignEditors() )
            continue;

        wxVariant   dummy;
        wxPGChoices choices;
        bool        writable;

        if( extractValueAndWritability( aSelection, name, dummy, writable, choices ) )
            availableProps.insert( name );
    }

    bool               writeable = true;
    std::set<wxString> existingProps;

    for( wxPropertyGridIterator it = m_grid->GetIterator(); !it.AtEnd(); it.Next() )
    {
        wxPGProperty* pgProp = it.GetProperty();
        wxString      name = pgProp->GetName();

        // Store the existing name before checking available properties so we can
        // remove the properties when they are no longer available
        existingProps.insert( name );

        if( !availableProps.count( name ) )
            continue;

        wxVariant   commonVal;
        wxPGChoices choices;

        extractValueAndWritability( aSelection, name, commonVal, writeable, choices );

        if( choices.GetCount() > 0 )
            pgProp->SetChoices( choices );

        pgProp->SetValue( commonVal );
        pgProp->ChangeFlag( PG_PROP_READONLY, !writeable );

        // If it's no longer writable any pending edits will be lost.  Life's tough.
        if( !writeable && pgProp == m_grid->GetSelection() && m_grid->IsEditorFocused() )
            m_grid->CommitChangesFromEditor();
    }

    if( !existingProps.empty() && existingProps == availableProps )
    {
        // A deferred rebuild hid the buttons and ends up here when the selection is unchanged
        updateCategoryButtons();
        return;
    }

    // Some difference exists:  start from scratch
    reset();

    std::map<wxPGProperty*, int>                   pgPropOrders;
    std::map<wxString, std::vector<wxPGProperty*>> pgPropGroups;

    for( const wxString& name : availableProps )
    {
        PROPERTY_BASE* property = commonProps[name];
        wxPGProperty*  pgProp = createPGProperty( property );
        wxVariant      commonVal;
        wxPGChoices    choices;

        if( !extractValueAndWritability( aSelection, name, commonVal, writeable, choices ) )
            continue;

        if( pgProp )
        {
            if( choices.GetCount() )
                pgProp->SetChoices( choices );

            pgProp->SetValue( commonVal );
            pgProp->ChangeFlag( PG_PROP_READONLY, !writeable );
            m_displayed.push_back( property );

            wxASSERT( displayOrder.count( name ) );
            pgPropOrders[pgProp] = displayOrder[name];
            pgPropGroups[property->Group()].emplace_back( pgProp );
        }
    }

    const wxString unspecifiedGroupCaption = _( "Basic Properties" );

    for( const wxString& groupName : groupDisplayOrder )
    {
        if( !pgPropGroups.contains( groupName )
            && std::ranges::none_of( m_categoryButtons,
                                     [&]( const CATEGORY_BUTTON& aButton )
                                     {
                                         return aButton.groupKey == groupName
                                                && ( aButton.forceCategory || groupName == _HKI( "Custom Properties" ) )
                                                && ( !aButton.enableFunc || aButton.enableFunc() );
                                     } ) )
        {
            continue;
        }

        std::vector<wxPGProperty*> properties;

        if( pgPropGroups.contains( groupName ) )
            properties = pgPropGroups[groupName];

        wxString groupCaption = wxGetTranslation( groupName );

        auto groupItem = new wxPropertyCategory( groupName.IsEmpty() ? unspecifiedGroupCaption : groupCaption );

        m_grid->Append( groupItem );

        std::sort( properties.begin(), properties.end(),
                   [&]( wxPGProperty*& aFirst, wxPGProperty*& aSecond )
                   {
                       return pgPropOrders[aFirst] < pgPropOrders[aSecond];
                   } );

        for( wxPGProperty* property : properties )
            m_grid->Append( property );
    }

    RecalculateSplitterPos();
    updateCategoryButtons();
}


bool DoesEditChangeNothing( const std::vector<wxVariant>& aCurrentValues, size_t aEditedCount,
                            const wxVariant& aNewValue )
{
    if( aEditedCount == 0 || aCurrentValues.size() != aEditedCount )
        return false;

    for( const wxVariant& current : aCurrentValues )
    {
        if( !( current == aNewValue ) )
            return false;
    }

    return true;
}


bool PROPERTIES_PANEL::getItemValue( EDA_ITEM* aItem, PROPERTY_BASE* aProperty, wxVariant& aValue )
{
    const wxAny& any = aItem->Get( aProperty );
    bool         converted = false;

    if( aProperty->HasChoices() )
    {
        // handle enums as ints, since there are no default conversion functions for wxAny
        int tmp;
        converted = any.GetAs<int>( &tmp );

        if( converted )
            aValue = wxVariant( tmp );
    }

    if( !converted ) // all other types
        converted = any.GetAs( &aValue );

    if( !converted )
    {
        wxString propName = aProperty->Name();
        propName.Replace( ' ', '_' );
        wxFAIL_MSG( wxString::Format( wxS( "Could not convert wxAny to wxVariant for %s::%s" ), aItem->GetClass(),
                                      propName ) );
    }

    return converted;
}


bool PROPERTIES_PANEL::extractValueAndWritability( const SELECTION& aSelection, const wxString& aPropName,
                                                   wxVariant& aValue, bool& aWritable, wxPGChoices& aChoices )
{
    PROPERTY_MANAGER& propMgr = PROPERTY_MANAGER::Instance();
    bool              different = false;
    bool              first = true;
    bool              isIdentifier = false;
    wxVariant         firstValue;

    aWritable = true;

    for( EDA_ITEM* item : aSelection )
    {
        PROPERTY_BASE* property = propMgr.GetProperty( item, aPropName );

        if( !property )
            return false;

        if( !propMgr.IsAvailableFor( TYPE_HASH( *item ), property, item ) )
            return false;

        if( property->IsHiddenFromPropertiesManager() )
            return false;

        if( property->IgnoreValue() )
            continue;

        wxPGChoices choices = property->GetChoices( item );

        if( first )
        {
            aChoices = choices;
            first = false;
        }
        else
        {
            wxArrayString labels = choices.GetLabels();
            wxArrayInt    values = choices.GetValuesForStrings( labels );

            if( labels != aChoices.GetLabels() || values != aChoices.GetValuesForStrings( labels ) )
                return false;
        }

        // If read-only for any of the selection, read-only for the whole selection.
        if( !propMgr.IsWriteableFor( TYPE_HASH( *item ), property, item ) )
            aWritable = false;

        wxVariant value;

        if( getItemValue( item, property, value ) )
        {
            if( aSelection.Front() == item )
            {
                firstValue = value;
                isIdentifier = isObjectIdentifier( property );
            }

            // Null value indicates different property values between items
            if( !different && ( property->IsIndeterminate( item ) || ( !aValue.IsNull() && value != aValue ) ) )
            {
                different = true;
                aValue.MakeNull();
            }
            else if( !different )
            {
                aValue = value;
            }
        }
        else
        {
            // getItemValue returned false -- not available for this item
            return false;
        }
    }

    // One object's own name stands for the selection's, and cannot be written to the others
    if( isIdentifier && aSelection.Size() > 1 )
    {
        aValue = firstValue;
        aWritable = false;
    }

    return true;
}


void PROPERTIES_PANEL::onShow( wxShowEvent& aEvent )
{
    if( aEvent.IsShown() )
        UpdateData();

    aEvent.Skip();
}


void PROPERTIES_PANEL::onLabelEditBegin( wxPropertyGridEvent& aEvent )
{
    wxPGProperty* pgProp = aEvent.GetProperty();

    if( !pgProp || !isKeyEditable( pgProp ) )
    {
        aEvent.Veto();
        return;
    }

    // Remember the original label so an invalid rename can be undone.
    m_editingOriginalLabel = pgProp->GetLabel();
}


void PROPERTIES_PANEL::onLabelEditEnding( wxPropertyGridEvent& aEvent )
{
    wxPGProperty* pgProp = aEvent.GetProperty();

    if( !pgProp || !isKeyEditable( pgProp ) )
        return;

    const wxString oldName = pgProp->GetBaseName();

    wxTextCtrl* labelEditor = m_grid->GetLabelEditor();
    wxString    newName;

    if( labelEditor )
        newName = labelEditor->GetValue();

    if( !m_pendingNewKey.IsEmpty() && oldName == m_pendingNewKey )
    {
        const wxString pendingKey = m_pendingNewKey;

        m_pendingNewKey.Clear();

        if( m_resolvingPendingKey )
        {
            if( newName.IsEmpty() || isKeyNameInUse( newName ) )
                onNewItemLeftBlank( pendingKey );
            else
                onKeyRenamed( oldName, newName );
        }
        else if( newName.IsEmpty() || isKeyNameInUse( newName ) )
        {
            CallAfter(
                    [this, pendingKey]()
                    {
                        onNewItemLeftBlank( pendingKey );
                    } );
        }
        else
        {
            CallAfter(
                    [this, oldName, newName]()
                    {
                        onKeyRenamed( oldName, newName );
                    } );
        }

        return;
    }

    if( newName == oldName )
        return;

    if( newName.IsEmpty() || isKeyNameInUse( newName ) )
    {
        const wxString originalLabel = m_editingOriginalLabel;

        CallAfter(
                [this, oldName, originalLabel, newName]()
                {
                    for( wxPropertyGridIterator it = m_grid->GetIterator(); !it.AtEnd(); it.Next() )
                    {
                        wxPGProperty* p = it.GetProperty();

                        if( p->GetBaseName() == oldName && p->GetLabel() == newName )
                        {
                            p->SetLabel( originalLabel );
                            m_grid->Refresh();
                            break;
                        }
                    }
                } );

        return;
    }

    CallAfter(
            [this, oldName, newName]()
            {
                onKeyRenamed( oldName, newName );
            } );
}


void PROPERTIES_PANEL::onRightClick( wxPropertyGridEvent& aEvent )
{
    wxPGProperty* pgProp = aEvent.GetProperty();

    if( !pgProp )
        return;

    m_contextMenuPropertyName = pgProp->GetBaseName();

    wxMenu* menu = new wxMenu;

    if( !buildContextMenu( *menu, pgProp ) )
    {
        delete menu;
        return;
    }

    // Defer showing the menu until the property event has finished
    const wxPoint pos = ScreenToClient( wxGetMousePosition() );
    CallAfter(
            [this, menu, pos]()
            {
                PopupMenu( menu, pos );
                delete menu;
            } );
}


void PROPERTIES_PANEL::settlePendingLabelEdit()
{
    if( !m_grid->GetLabelEditor() )
    {
        m_pendingNewKey.Clear();
        return;
    }

    const wxString newName = m_grid->GetLabelEditor()->GetValue();
    const wxString pendingKey = m_pendingNewKey;

    m_resolvingPendingKey = true;
    m_grid->EndLabelEdit( true );
    m_resolvingPendingKey = false;

    if( pendingKey.IsEmpty() )
        return;

    if( newName.IsEmpty() || isKeyNameInUse( newName ) )
        onNewItemLeftBlank( pendingKey );
    else if( newName != pendingKey )
        onKeyRenamed( pendingKey, newName );
}


void PROPERTIES_PANEL::beginLabelEdit( const wxString& aKey, bool aStartBlank )
{
    for( wxPropertyGridIterator it = m_grid->GetIterator(); !it.AtEnd(); it.Next() )
    {
        wxPGProperty* p = it.GetProperty();

        if( !p->IsCategory() && p->GetBaseName() == aKey )
        {
            m_grid->SelectProperty( p );
            m_grid->BeginLabelEdit( 0 );

            if( aStartBlank && m_grid->GetLabelEditor() )
                m_grid->GetLabelEditor()->SetValue( wxEmptyString );

            break;
        }
    }
}


bool PROPERTIES_PANEL::doesClaimKey( const KEY_PRESS& aKey ) const
{
    if( aKey.keyCode != WXK_TAB || aKey.isCtrlDown || aKey.isAltDown || aKey.isMetaDown || aKey.isPhysicalCtrlDown )
        return false;

    return rowToStepTo( !aKey.isShiftDown ) != nullptr;
}


wxPGProperty* PROPERTIES_PANEL::rowToStepTo( bool aIsForward ) const
{
    auto isTabStop = []( wxPGProperty* aProp )
    {
        return aProp && !aProp->IsCategory() && aProp->IsVisible() && aProp->IsEnabled()
               && !aProp->HasFlag( PG_PROP_READONLY ) && aProp->GetEditorClass();
    };

    auto step = [aIsForward]( wxPropertyGridIterator& aIt )
    {
        if( aIsForward )
            aIt.Next();
        else
            aIt.Prev();
    };

    auto findTarget = [&]( wxPropertyGridIterator aIt )
    {
        while( !aIt.AtEnd() )
        {
            if( isTabStop( aIt.GetProperty() ) )
                return aIt.GetProperty();

            step( aIt );
        }

        return static_cast<wxPGProperty*>( nullptr );
    };

    if( wxPGProperty* current = m_grid->GetSelectedProperty() )
    {
        wxPropertyGridIterator it = m_grid->GetIterator( wxPG_ITERATE_VISIBLE, current );
        step( it );

        if( wxPGProperty* target = findTarget( it ) )
            return target;
    }

    // Wrap around (or pick a starting property if nothing is selected)
    return findTarget( m_grid->GetIterator( wxPG_ITERATE_VISIBLE, aIsForward ? wxTOP : wxBOTTOM ) );
}


void PROPERTIES_PANEL::stepRow( bool aIsForward )
{
    // wxPropertyGrid::PerformValidation() fails to return true when the event is vetoed (though the code looks like it
    // does it).  Anyway, for now make sure that we catch it.
    m_ValueChangeVetoed = false;

    if( !m_grid->CommitChangesFromEditor() || m_ValueChangeVetoed )
        return;

    // Asked again after the commit, which may have changed the rows
    if( wxPGProperty* target = rowToStepTo( aIsForward ) )
        m_grid->SelectProperty( target, true );
}


void PROPERTIES_PANEL::onCharHook( wxKeyEvent& aEvent )
{
    if( aEvent.GetKeyCode() == 'C' && aEvent.GetModifiers() == wxMOD_CONTROL )
    {
        // Let an open editor run it's own internal copy action
        if( !m_grid->IsEditorFocused() )
        {
            if( wxPGProperty* prop = m_grid->GetSelectedProperty() )
            {
                if( wxTheClipboard->Open() )
                {
                    wxTheClipboard->SetData( new wxTextDataObject( prop->GetValueAsString() ) );
                    wxTheClipboard->Close();
                    return;
                }
            }
        }
    }

    if( aEvent.GetKeyCode() == WXK_SPACE )
    {
        if( wxPGProperty* prop = m_grid->GetSelectedProperty() )
        {
            if( prop->GetValueType() == wxT( "bool" ) )
            {
                m_grid->SetPropertyValue( prop, !prop->GetValue().GetBool() );
                return;
            }
        }
    }

    if( aEvent.GetKeyCode() == WXK_RETURN || aEvent.GetKeyCode() == WXK_NUMPAD_ENTER || aEvent.GetKeyCode() == WXK_DOWN
        || aEvent.GetKeyCode() == WXK_UP )
    {
        // wxPropertyGrid::PerformValidation() fails to return true when the event is vetoed
        // (though the code looks like it does it).  Anyway, for now make sure that we catch
        // it.
        m_ValueChangeVetoed = false;

        if( !m_grid->CommitChangesFromEditor() || m_ValueChangeVetoed )
            return;

        CallAfter(
                [this]()
                {
                    if( wxPGProperty* prop = m_grid->GetSelectedProperty() )
                        m_grid->SelectProperty( prop, true );
                } );
    }

    aEvent.Skip();
}


void PROPERTIES_PANEL::RecalculateSplitterPos()
{
    if( m_documentRowsView->IsShown() && doesFitShownLabelColumn() )
    {
        // Every label whole, and the values get the rest of the width
        if( int position = static_cast<PROPERTIES_PANEL_GRID*>( m_grid )->LabelColumnFitPosition(); position > 0 )
        {
            m_grid->SetSplitterPosition( position );
            return;
        }
    }

    if( m_splitter_key_proportion < 0 )
        m_grid->CenterSplitter();
    else
        m_grid->SetSplitterPosition( m_splitter_key_proportion * m_grid->GetSize().x );
}


void PROPERTIES_PANEL::SetSplitterProportion( float aProportion )
{
    m_splitter_key_proportion = aProportion;
    RecalculateSplitterPos();
}


void PROPERTIES_PANEL::addCategoryButton( const wxString& aGroupKey, const wxString& aTooltip, BITMAPS aBitmap,
                                          std::function<void()> aAction, std::function<bool()> aEnableFunc,
                                          bool aForceCategory )
{
    BITMAP_BUTTON* button = new BITMAP_BUTTON( m_grid, wxID_ANY );
    button->SetBitmap( KiBitmapBundle( aBitmap ) );
    button->SetToolTip( aTooltip );
    button->Hide();

    button->Bind( wxEVT_BUTTON,
                  [this, button]( wxCommandEvent& )
                  {
                      for( CATEGORY_BUTTON& entry : m_categoryButtons )
                      {
                          if( entry.button == button )
                          {
                              entry.action();
                              return;
                          }
                      }
                  } );

    m_categoryButtons.emplace_back( CATEGORY_BUTTON{ .button = button,
                                                     .groupKey = aGroupKey,
                                                     .action = std::move( aAction ),
                                                     .enableFunc = std::move( aEnableFunc ),
                                                     .forceCategory = aForceCategory } );
}


wxPGProperty* PROPERTIES_PANEL::categoryForGroup( const wxString& aGroupKey ) const
{
    const wxString caption = wxGetTranslation( aGroupKey );

    for( wxPropertyGridIterator it = m_grid->GetIterator( wxPG_ITERATE_VISIBLE ); !it.AtEnd(); it.Next() )
    {
        if( wxPGProperty* pgProp = it.GetProperty(); pgProp->IsCategory() && pgProp->GetLabel() == caption )
            return pgProp;
    }

    return nullptr;
}


void PROPERTIES_PANEL::updateCategoryButtons()
{
    positionCategoryButtons();
}


void PROPERTIES_PANEL::hideCategoryButtons()
{
    for( CATEGORY_BUTTON& entry : m_categoryButtons )
        entry.button->Hide();
}


void PROPERTIES_PANEL::positionCategoryButtons()
{
    const int rightEdgeBase = m_grid->GetClientSize().x - m_grid->FromDIP( 4 );
    int       nextRightEdge = rightEdgeBase;
    wxString  currentRow;
    bool      haveCurrentRow = false;

    for( CATEGORY_BUTTON& entry : m_categoryButtons )
    {
        if( bool sameRow = haveCurrentRow && currentRow == entry.groupKey; !sameRow )
        {
            currentRow = entry.groupKey;
            haveCurrentRow = true;
            nextRightEdge = rightEdgeBase;
        }

        wxPGProperty* category = categoryForGroup( entry.groupKey );
        bool          visible = false;
        int           rowY = 0;
        int           rowHeight = m_grid->GetRowHeight();

        if( category && ( !entry.enableFunc || entry.enableFunc() ) )
        {
            rowY = m_grid->CalcScrolledPosition( wxPoint( 0, category->GetY() ) ).y;
            visible = ( rowY + rowHeight > 0 ) && ( rowY < m_grid->GetClientSize().y );
        }

        if( !visible )
        {
            entry.button->Hide();
            continue;
        }

        const wxSize btnSize = entry.button->GetSize();
        const int    btnY = rowY + ( rowHeight - btnSize.y ) / 2;
        const int    btnX = nextRightEdge - btnSize.x;

        if( !entry.button->IsShown() )
            entry.button->Show();

        entry.button->SetPosition( wxPoint( std::max( 0, btnX ), std::max( 0, btnY ) ) );
        entry.button->Raise();

        nextRightEdge = btnX - m_grid->FromDIP( 2 );
    }

    m_documentRowsView->PositionRowControls();
}
