/*
 * This program source code file is part of KICAD, a free EDA CAD application.
 *
 * Copyright (C) 2016 CERN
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
#ifndef PROPERTIES_PANEL_H
#define PROPERTIES_PANEL_H

#include <wx/panel.h>
#include <wx/propgrid/propgrid.h>
#include <wx/timer.h>

#include <tool/selection.h>
#include <widgets/document_properties.h>
#include <widgets/placement_properties.h>

#include <bitmaps/bitmaps_list.h>
#include <vector>
#include <memory>
#include <functional>


class EDA_BASE_FRAME;
class EDA_ITEM;
class PROPERTY_BASE;
class BITMAP_BUTTON;
class wxPropertyGridEvent;
class ROW_CHOICE_CONTROL;
class WX_GRID;
class wxStaticText;

enum class BITMAPS : unsigned int;


enum PROPERTIES_PANEL_CONTEXT_MENU_IDS
{
    ID_CTX_ADD_FIELD = wxID_HIGHEST + 1000,
    ID_CTX_ADD_CUSTOM_PROPERTY,
    ID_CTX_REMOVE_FIELD,
    ID_CTX_REMOVE_CUSTOM_PROPERTY,
};

/**
 * Say whether an edit in the grid changes nothing: every item already holds the value the edit gives. Such an edit must
 * not make an undo entry, or one Ctrl+Z would only undo that entry and leave the real change (#506).
 *
 * @param aCurrentValues is the value each edited item holds now; an item whose value could not be read is left out of
 *                       it, so an edit that cannot be judged counts as a change
 * @param aEditedCount is the number of items the edit applies to
 * @param aNewValue is the value the edit gives each of them
 * @return true when the edit applies to at least one item and every item already holds aNewValue
 */
bool DoesEditChangeNothing( const std::vector<wxVariant>& aCurrentValues, size_t aEditedCount,
                            const wxVariant& aNewValue );


class PROPERTIES_PANEL : public wxPanel, public PLACEMENT_PROPERTIES_HOST
{
    friend class PROPERTIES_PANEL_GRID;

public:
    PROPERTIES_PANEL( wxWindow* aParent, EDA_BASE_FRAME* aFrame );
    virtual ~PROPERTIES_PANEL();

    virtual void UpdateData() = 0;

    virtual void AfterCommit() {}

    wxPropertyGrid* GetPropertyGrid() { return m_grid; }

    int PropertiesCount() const { return m_displayed.size(); }

    const std::vector<PROPERTY_BASE*>& Properties() const { return m_displayed; }

    void RecalculateSplitterPos();

    void  SetSplitterProportion( float aProportion );
    float SplitterProportion() const { return m_splitter_key_proportion; }

    /// @return true while the grid shows the document's own properties because nothing is selected
    bool ShowsDocumentProperties() const { return m_documentMode; }

    /// The document row with this key, as the grid last built it, or nullptr.
    const DOCUMENT_PROPERTY* FindDocumentProperty( const wxString& aKey ) const;

    /// The control over the full-width document row with this key, as the grid last built it, or nullptr.
    ROW_CHOICE_CONTROL* FindRowControl( const wxString& aKey ) const;

    /// The table below the document rows, as the panel last read it; empty when none is shown.
    const DOCUMENT_TABLE& DocumentTable() const { return m_documentTable; }

    /**
     * Re-read every document row from the real settings and update the rows that changed; rebuild the grid when
     * the set of rows or a row's choices changed.  Does nothing unless the grid shows the document properties.
     */
    void RefreshDocumentProperties( bool aIncludeInfo = true );

    /**
     * Show the rows \a aRows builds under \a aTitle in place of the document's own, while a placement is paused
     * (Altium's Tab, #298), with \a aTable below them when it is not empty (a pour's corners, #760). They show while
     * nothing is selected, built again at each refresh (#906), and their labels are shown whole. On the base class, so
     * any editor's panel can host a paused placement (#921).
     */
    void ShowPlacementProperties( const wxString& aTitle, PLACEMENT_ROWS aRows, DOCUMENT_TABLE aTable = {} ) override;

    /// Go back to the document's own properties.
    void HidePlacementProperties() override;

    /// True while a paused placement's properties are shown.
    bool IsShowingPlacementProperties() const { return static_cast<bool>( m_placementRows ); }

protected:
    /**
     * The document-level properties to show when nothing is selected, as Altium's Properties panel does.
     * An editor that has none returns an empty set and the panel keeps its "No objects selected" caption.
     */
    virtual DOCUMENT_PROPERTIES documentProperties() { return {}; }

    /// The caption over the document properties, e.g. "Board".
    virtual wxString documentTitle() { return wxEmptyString; }

    /// The read-only table shown below the document rows, e.g. a pour's corners while its placement is paused.
    virtual DOCUMENT_TABLE documentTable() { return {}; }

    /**
     * @return true when the document rows' label column is sized to the longest shown label, with the values
     *         given the rest of the width, rather than set by the user's splitter proportion
     */
    virtual bool doesFitLabelColumn() const { return false; }

    /// Fill the grid from documentProperties(); @return false when there are none.
    bool rebuildDocumentProperties( bool aIncludeInfo = true );

    /// Apply an edit of a document row to the real setting.  @return true when the event was a document edit.
    bool onDocumentValueChanged( wxPropertyGridEvent& aEvent );

    /**
     * Generates the property grid for a given selection of items.
     *
     * @param aSelection is a set of items to show properties for.
     */
    virtual void rebuildProperties( const SELECTION& aSelection );

    virtual wxPGProperty* createPGProperty( const PROPERTY_BASE* aProperty ) const = 0;

    // Event handlers
    /**
     * An edit of a selection's property, as it is made and once it is made. The panel takes the grid's events itself
     * (onGridValueChanging, onGridValueChanged) and calls these for a selection's rows only: an edit of a document
     * row never reaches them, so an override need not guard against one (#921).
     */
    virtual void valueChanging( wxPropertyGridEvent& aEvent ) { aEvent.Skip(); }
    virtual void valueChanged( wxPropertyGridEvent& aEvent ) { aEvent.Skip(); }
    void         onCharHook( wxKeyEvent& aEvent );
    void         onShow( wxShowEvent& aEvent );

    virtual void OnLanguageChanged( wxCommandEvent& aEvent );

    virtual bool isKeyEditable( const wxPGProperty* aPGProp [[maybe_unused]] ) const { return false; }
    virtual bool isKeyNameInUse( const wxString& aName [[maybe_unused]] ) const { return false; }
    virtual void onKeyRenamed( const wxString& aOldName [[maybe_unused]], const wxString& aNewName [[maybe_unused]] ) {}

    virtual void onLabelEditBegin( wxPropertyGridEvent& aEvent );
    virtual void onLabelEditEnding( wxPropertyGridEvent& aEvent );

    virtual bool buildContextMenu( wxMenu& aMenu [[maybe_unused]], wxPGProperty* aPGProp [[maybe_unused]] )
    {
        return false;
    }
    virtual void onNewItemLeftBlank( const wxString& aKey [[maybe_unused]] ) {}
    void         onRightClick( wxPropertyGridEvent& aEvent );

    void beginLabelEdit( const wxString& aKey, bool aStartBlank = false );

    /// Synchronously ends any in-progress label edit; potentially canceling a newly added row
    void settlePendingLabelEdit();

    /**
     * Utility to fetch a property value and convert to wxVariant
     * Precondition: aItem is known to have property aProperty
     * @return true if conversion succeeded
     */
    virtual bool getItemValue( EDA_ITEM* aItem, PROPERTY_BASE* aProperty, wxVariant& aValue );

    /**
     * Processes a selection and determines whether the given property should be available or not
     * and what the common value should be for the items in the selection.
     *
     * @param aSelection is a set of EDA_ITEMs to process
     * @param aPropName is the property to look up
     * @param aValue will be filled with the value common to the selection, or null if different
     * @param aWritable will be set to whether or not the property can be written for the selection
     * @param aChoices
     * @return true if the property is available for all the items in the selection
     */
    bool extractValueAndWritability( const SELECTION& aSelection, const wxString& aPropName, wxVariant& aValue,
                                     bool& aWritable, wxPGChoices& aChoices );

    /**
     * Registers an overlay button on a category caption row.  The button is shown
     * when its category row is on-screen and selection-appropriate (the optional
     * enable predicate is consulted; it is re-evaluated on every rebuild).
     *
     * TODO it would be nice to remove this hack by getting upstream wxWidgets to support
     * customizing/subclassing the property group widgets
     *
     * @param aGroupKey is the untranslated group name (e.g. _HKI( "Fields" )).
     * @param aTooltip is the tooltip text (translated by the caller).
     * @param aBitmap is the icon shown on the button.
     * @param aAction is invoked when the button is clicked.
     * @param aEnableFunc optionally controls visibility (evaluated on each rebuild).
     * @param aForceCategory optionally forces the category caption row to be emitted
     *        during rebuilds (only when aEnableFunc, if set, returns true).
     */
    void addCategoryButton( const wxString& aGroupKey, const wxString& aTooltip, BITMAPS aBitmap,
                            std::function<void()> aAction, std::function<bool()> aEnableFunc = nullptr,
                            bool aForceCategory = false );

    /// Updates overlay button visibility/positions; called after rebuilds and on scroll.
    void updateCategoryButtons();

    /// Hides all overlay buttons (used when no selection or a rebuild is deferred).
    void hideCategoryButtons();

    void positionCategoryButtons();

    /// Place each full-width row's control over its row, and hide those whose row is hidden or scrolled away.
    void positionRowControls();

    /// Select the shown row above (or, when \a aIsDown, below) the full-width row \a aKey, and give the grid the keys.
    void leaveRowControl( const wxString& aKey, bool aIsDown );

    /// Remove the full-width rows' controls, as the rows they cover go.
    void clearRowControls();

    /// Read the shown table again (shownDocumentTable) and show it, or hide the table when there is none.
    void refreshDocumentTable();

    /// What the grid shows while nothing is selected: a paused placement's rows while one is shown, else the
    /// document's own (documentProperties).
    DOCUMENT_PROPERTIES shownDocumentRows();

    /// The caption over shownDocumentRows(): the placement's title, else documentTitle().
    wxString shownDocumentTitle();

    /// The table below shownDocumentRows(): the placement's, else documentTable().
    DOCUMENT_TABLE shownDocumentTable();

    /// True when the label column fits the longest label: always for a placement, else doesFitLabelColumn().
    bool doesFitShownLabelColumn() const;

    /// The grid's change events, taken by the panel itself: a document row's edit is applied here, and a selection's
    /// goes to the virtual valueChanging() and valueChanged() (#921).
    void onGridValueChanging( wxPropertyGridEvent& aEvent );
    void onGridValueChanged( wxPropertyGridEvent& aEvent );

    /// Find the caption row for the given untranslated group name, if present.
    wxPGProperty* categoryForGroup( const wxString& aGroupKey ) const;

    wxStaticText* m_caption;

public:
    int  m_SuppressGridChangeEvents;
    bool m_ValueChangeVetoed;

protected:
    std::vector<PROPERTY_BASE*> m_displayed; // no ownership of pointers
    wxPropertyGrid*             m_grid;
    EDA_BASE_FRAME*             m_frame;

    /// Proportion of the grid column splitter that is used for the key column (0.0 - 1.0)
    float m_splitter_key_proportion;

    /// Not CallAfter(): on macOS the pending-event queue is drained from inside tool events,
    /// where a deferred rebuild would only re-defer itself forever.
    wxTimer m_deferredRebuildTimer;

    wxString m_editingOriginalLabel;

    wxString m_contextMenuPropertyName;

    struct CATEGORY_BUTTON
    {
        BITMAP_BUTTON*        button;
        wxString              groupKey; ///< untranslated group name of host category
        std::function<void()> action;
        std::function<bool()> enableFunc; ///< optional extra enable predicate

        /// Emit the category caption row even when it has no properties; the row is
        /// only forced on rebuilds where enableFunc() (if set) returns true.
        bool forceCategory = false;
    };

    std::vector<CATEGORY_BUTTON> m_categoryButtons;

    /// True while settling a pending label edit synchronously (see settlePendingLabelEdit).
    bool m_resolvingPendingKey = false;

    /// Key of a freshly-added blank field/custom property awaiting a name from the user.
    wxString m_pendingNewKey;

    /// True while the grid shows documentProperties() rather than the properties of a selection.
    bool m_documentMode = false;

    /// The rows the grid was last built from (their closures read the real settings).
    DOCUMENT_PROPERTIES m_documentRows;

    /// A control laid over a full-width document row, whose grid cell under it is empty and read-only.
    struct ROW_CONTROL
    {
        wxString            key; ///< the row's key
        ROW_CHOICE_CONTROL* control;
    };

    std::vector<ROW_CONTROL> m_rowControls;

    DOCUMENT_TABLE m_documentTable;
    wxStaticText*  m_tableCaption = nullptr;
    WX_GRID*       m_table = nullptr;

    wxString       m_placementTitle;
    PLACEMENT_ROWS m_placementRows; ///< empty while no paused placement's properties are shown
    DOCUMENT_TABLE m_placementTable;
};


class SUPPRESS_GRID_CHANGED_EVENTS
{
public:
    SUPPRESS_GRID_CHANGED_EVENTS( PROPERTIES_PANEL* aPanel );
    ~SUPPRESS_GRID_CHANGED_EVENTS();

private:
    PROPERTIES_PANEL* m_panel;
};

#endif /* PROPERTIES_PANEL_H */
