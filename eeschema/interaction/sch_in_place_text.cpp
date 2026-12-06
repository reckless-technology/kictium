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

#include "sch_in_place_text.h"

#include <i18n_utility.h>
#include <project.h>
#include <string_utils.h>
#include <template_fieldnames.h>
#include <validators.h>
#include <sch_collectors.h>
#include <sch_commit.h>
#include <sch_edit_frame.h>
#include <sch_field.h>
#include <sch_label.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <schematic.h>
#include <wx/intl.h>


namespace
{

/// The variant being edited, which a field's text is read and written under
wxString currentVariant( const SCH_FIELD* aField )
{
    return aField->Schematic() ? aField->Schematic()->GetCurrentVariant() : wxString();
}


bool isMultiLine( const wxString& aText )
{
    return aText.Contains( wxT( '\n' ) ) || aText.Contains( wxT( '\r' ) );
}


/// Whether \a aField, whose kind is FIELD, is one the dialog edits as text and the box may take over
bool isEditableField( const SCH_FIELD* aField )
{
    const EDA_ITEM* parent = aField->GetParent();

    if( !parent )
        return false;

    switch( parent->Type() )
    {
    case SCH_SYMBOL_T:
        // The "edit footprint" command refuses a power symbol, which has none
        return !( aField->GetId() == FIELD_T::FOOTPRINT && static_cast<const SCH_SYMBOL*>( parent )->IsPower() );

    case SCH_SHEET_T:
        // The file name names a file on disk, and its dialog does more than set text
        return aField->GetId() != FIELD_T::SHEET_FILENAME;

    case SCH_GLOBAL_LABEL_T:
        // The intersheet references are computed
        return aField->GetId() != FIELD_T::INTERSHEET_REFS;

    case SCH_LABEL_T:
    case SCH_HIER_LABEL_T:
    case SCH_DIRECTIVE_LABEL_T: return true;

    default: return false;
    }
}

} // namespace


IN_PLACE_TEXT_KIND SCH_IN_PLACE_TEXT::KindOfType( KICAD_T aType )
{
    switch( aType )
    {
    case SCH_FIELD_T: return IN_PLACE_TEXT_KIND::FIELD;
    case SCH_LABEL_T:
    case SCH_GLOBAL_LABEL_T:
    case SCH_HIER_LABEL_T: return IN_PLACE_TEXT_KIND::LABEL;
    case SCH_SHEET_PIN_T: return IN_PLACE_TEXT_KIND::SHEET_PIN;
    case SCH_TEXT_T: return IN_PLACE_TEXT_KIND::PLAIN_TEXT;
    default: return IN_PLACE_TEXT_KIND::NOT_EDITABLE;
    }
}


bool SCH_IN_PLACE_TEXT::IsEditable( const EDA_ITEM* aItem )
{
    if( !aItem )
        return false;

    const IN_PLACE_TEXT_KIND kind = KindOfType( aItem->Type() );

    if( kind == IN_PLACE_TEXT_KIND::NOT_EDITABLE )
        return false;

    const SCH_ITEM* item = static_cast<const SCH_ITEM*>( aItem );

    if( kind == IN_PLACE_TEXT_KIND::FIELD && !isEditableField( static_cast<const SCH_FIELD*>( item ) ) )
        return false;

    return !isMultiLine( InitialText( item ) );
}


SCH_FIELD* SCH_IN_PLACE_TEXT::ValueFieldToEdit( EDA_ITEM* aItem )
{
    if( !aItem || aItem->Type() != SCH_SYMBOL_T )
        return nullptr;

    SCH_FIELD* valueField = static_cast<SCH_SYMBOL*>( aItem )->GetField( FIELD_T::VALUE );

    if( !valueField || !valueField->IsVisible() || InitialText( valueField ).IsEmpty() || !IsEditable( valueField ) )
        return nullptr;

    return valueField;
}


wxString SCH_IN_PLACE_TEXT::InitialText( const SCH_ITEM* aItem )
{
    const SCHEMATIC* schematic = aItem->Schematic();

    switch( KindOfType( aItem->Type() ) )
    {
    case IN_PLACE_TEXT_KIND::FIELD:
    {
        const SCH_FIELD* field = static_cast<const SCH_FIELD*>( aItem );

        if( !schematic )
            return field->GetText();

        const SCH_SHEET_PATH& sheetPath = schematic->CurrentSheet();

        return schematic->ConvertKIIDsToRefs( field->GetText( &sheetPath, currentVariant( field ) ) );
    }

    case IN_PLACE_TEXT_KIND::LABEL:
    {
        wxString text = UnescapeString( static_cast<const SCH_LABEL_BASE*>( aItem )->GetText() );

        return schematic ? schematic->ConvertKIIDsToRefs( text ) : text;
    }

    case IN_PLACE_TEXT_KIND::SHEET_PIN: return UnescapeString( static_cast<const SCH_SHEET_PIN*>( aItem )->GetText() );

    case IN_PLACE_TEXT_KIND::PLAIN_TEXT:
    {
        wxString text = static_cast<const SCH_TEXT*>( aItem )->GetText();

        return schematic ? schematic->ConvertKIIDsToRefs( text ) : text;
    }

    default: return wxEmptyString;
    }
}


wxString SCH_IN_PLACE_TEXT::Caption( const SCH_ITEM* aItem )
{
    switch( KindOfType( aItem->Type() ) )
    {
    case IN_PLACE_TEXT_KIND::FIELD:
    {
        const SCH_FIELD* field = static_cast<const SCH_FIELD*>( aItem );
        wxString         caption;

        // The caption the field dialog's edit gives
        if( field->IsMandatory() )
            caption.Printf( _( "Edit %s Field" ), TitleCaps( GetDefaultFieldName( field->GetId(), TRANSLATED ) ) );
        else
            caption.Printf( _( "Edit '%s' Field" ), field->GetName() );

        return caption;
    }

    case IN_PLACE_TEXT_KIND::LABEL: return _( "Edit Label Properties" );
    case IN_PLACE_TEXT_KIND::SHEET_PIN: return _( "Edit Sheet Pin Properties" );
    case IN_PLACE_TEXT_KIND::PLAIN_TEXT: return _( "Edit Text Properties" );
    default: return wxEmptyString;
    }
}


bool SCH_IN_PLACE_TEXT::SetFieldTextOnParent( SCH_FIELD* aField, const wxString& aText,
                                              const SCH_SHEET_PATH* aSheetPath )
{
    SCH_SHEET_PATH sheetPath;
    wxString       variantName;

    if( aField->Schematic() )
    {
        sheetPath = aField->Schematic()->CurrentSheet();
        variantName = aField->Schematic()->GetCurrentVariant();
    }

    SCH_ITEM* parent = dynamic_cast<SCH_ITEM*>( aField->GetParent() );

    if( parent && parent->Type() == SCH_SYMBOL_T )
    {
        SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( parent );

        if( aField->GetId() == FIELD_T::REFERENCE )
            symbol->SetUserRef( *aSheetPath, aText );
        else
            symbol->SetFieldText( aField->GetName(), aText, &sheetPath, variantName );

        return true;
    }

    if( parent && parent->Type() == SCH_SHEET_T && !aField->IsMandatory() )
    {
        static_cast<SCH_SHEET*>( parent )->SetFieldText( aField->GetName(), aText, &sheetPath, variantName );
        return true;
    }

    return false;
}


void SCH_IN_PLACE_TEXT::SyncOtherUnits( SCH_COMMIT* aCommit, SCH_EDIT_FRAME* aFrame, SCH_FIELD* aField,
                                        const wxString& aText, const SCH_SHEET_PATH* aSheetPath )
{
    SCH_SYMBOL* symbol = dynamic_cast<SCH_SYMBOL*>( aField->GetParent() );
    FIELD_T     fieldId = aField->GetId();

    // The value, footprint and datasheet fields should be kept in sync in multi-unit parts.
    // Of course the symbol must be annotated to collect other units.
    if( !symbol || !aField->Schematic() || !symbol->IsAnnotated( aSheetPath )
        || ( fieldId != FIELD_T::VALUE && fieldId != FIELD_T::FOOTPRINT && fieldId != FIELD_T::DATASHEET ) )
    {
        return;
    }

    wxString variantName = aField->Schematic() ? aField->Schematic()->GetCurrentVariant() : wxString();
    wxString ref = symbol->GetRef( aSheetPath );
    int      unit = symbol->GetUnit();
    LIB_ID   libId = symbol->GetLibId();

    for( SCH_SHEET_PATH& sheet : aField->Schematic()->Hierarchy() )
    {
        SCH_SCREEN*              screen = sheet.LastScreen();
        std::vector<SCH_SYMBOL*> otherUnits;

        CollectOtherUnits( ref, unit, libId, sheet, &otherUnits );

        for( SCH_SYMBOL* otherUnit : otherUnits )
        {
            aCommit->Modify( otherUnit, screen );
            otherUnit->GetField( fieldId )->SetText( aText, &sheet, variantName );

            if( aFrame )
                aFrame->UpdateItem( otherUnit, false, true );
        }
    }
}


namespace
{

IN_PLACE_TEXT_RESULT applyToField( SCH_COMMIT& aCommit, SCH_SCREEN* aScreen, SCH_FIELD* aField,
                                   const wxString& aEnteredText, SCH_SHEET_PATH* aSheetPath, SCH_EDIT_FRAME* aFrame,
                                   wxString* aError )
{
    const FIELD_T fieldId = aField->GetId();
    wxString      text = UnescapeString( aEnteredText );
    wxString      message = GetFieldValidationErrorMessage( fieldId, aEnteredText );

    // A reference is the base the user typed, and is refused when it clashes with the sheet's suffixes
    const SCH_SYMBOL* symbol = dynamic_cast<const SCH_SYMBOL*>( aField->GetParentSymbol() );

    if( message.IsEmpty() && fieldId == FIELD_T::REFERENCE && symbol && symbol->Schematic() )
    {
        wxString base;

        message = symbol->BaseRefFromUser( symbol->Schematic()->CurrentSheet(), text, base );

        if( message.IsEmpty() )
            text = base;
    }

    if( !message.IsEmpty() )
    {
        if( aError )
            *aError = message;

        return IN_PLACE_TEXT_RESULT::REJECTED;
    }

    // The dialog's edit stages the field before its text changes, unless it is already being edited or moved
    if( aField->GetEditFlags() == 0 )
        aCommit.Modify( aField, aScreen );

    // Convert any text variable cross-references to their UUIDs, and a path to a file URI
    text = aField->Schematic()->ConvertRefsToKIIDs( text );

    if( fieldId != FIELD_T::SHEET_FILENAME )
    {
        const PROJECT* project = aFrame ? &aFrame->Prj() : &aField->Schematic()->Project();

        text = ConvertPathToFileUri( text, project );
    }

    const bool isTextSetOnParent = SCH_IN_PLACE_TEXT::SetFieldTextOnParent( aField, text, aSheetPath );

    if( !isTextSetOnParent )
        aField->SetText( text );

    SCH_IN_PLACE_TEXT::SyncOtherUnits( &aCommit, aFrame, aField, text, aSheetPath );

    // A new sheet name is in the hierarchy navigator
    if( aFrame && fieldId == FIELD_T::SHEET_NAME )
        aFrame->UpdateLabelsHierarchyNavigator();

    return IN_PLACE_TEXT_RESULT::CHANGED;
}


IN_PLACE_TEXT_RESULT applyToLabel( SCH_COMMIT& aCommit, SCH_SCREEN* aScreen, SCH_LABEL_BASE* aLabel,
                                   const wxString& aEnteredText, wxString* aError )
{
    // Labels need escaping, and text variable cross-references are converted to their UUIDs
    wxString text = aLabel->Schematic()->ConvertRefsToKIIDs( EscapeString( aEnteredText, CTX_NETNAME ) );
    wxString visibleText = text;

    visibleText.Trim( false ).Trim( true );

    if( visibleText.IsEmpty() )
    {
        if( aError )
            *aError = _( "Label can not be empty." );

        return IN_PLACE_TEXT_RESULT::REJECTED;
    }

    if( aLabel->GetEditFlags() == 0 )
        aCommit.Modify( aLabel, aScreen );

    aLabel->SetText( text );

    const AUTOPLACE_ALGO fieldsAutoplaced = aLabel->GetFieldsAutoplaced();

    if( fieldsAutoplaced == AUTOPLACE_AUTO || fieldsAutoplaced == AUTOPLACE_MANUAL )
        aLabel->AutoplaceFields( aScreen, fieldsAutoplaced );

    return IN_PLACE_TEXT_RESULT::CHANGED;
}


IN_PLACE_TEXT_RESULT applyToSheetPin( SCH_COMMIT& aCommit, SCH_SCREEN* aScreen, SCH_SHEET_PIN* aPin,
                                      const wxString& aEnteredText, wxString* aError )
{
    wxString name = EscapeString( aEnteredText, CTX_NETNAME );
    wxString visibleName = name;

    visibleName.Trim( false ).Trim( true );

    if( visibleName.IsEmpty() )
    {
        if( aError )
            *aError = _( "Sheet pin name can not be empty." );

        return IN_PLACE_TEXT_RESULT::REJECTED;
    }

    // The sheet is what the undo list keeps for a pin
    if( !aPin->IsNew() )
        aCommit.Modify( aPin->GetParent(), aScreen );

    aPin->SetText( name );

    return IN_PLACE_TEXT_RESULT::CHANGED;
}


IN_PLACE_TEXT_RESULT applyToText( SCH_COMMIT& aCommit, SCH_SCREEN* aScreen, SCH_TEXT* aText,
                                  const wxString& aEnteredText )
{
    wxString text = aEnteredText;

    if( SCHEMATIC* schematic = aText->Schematic() )
        text = schematic->ConvertRefsToKIIDs( text );

    if( aText->GetEditFlags() == 0 )
        aCommit.Modify( aText, aScreen );

    aText->SetText( text );

    return IN_PLACE_TEXT_RESULT::CHANGED;
}

} // namespace


IN_PLACE_TEXT_RESULT SCH_IN_PLACE_TEXT::Apply( SCH_COMMIT& aCommit, SCH_SCREEN* aScreen, SCH_ITEM* aItem,
                                               const wxString& aEnteredText, SCH_SHEET_PATH* aSheetPath,
                                               SCH_EDIT_FRAME* aFrame, wxString* aError )
{
    if( !IsEditable( aItem ) || !aItem->Schematic() )
        return IN_PLACE_TEXT_RESULT::REJECTED;

    if( aEnteredText == InitialText( aItem ) )
        return IN_PLACE_TEXT_RESULT::UNCHANGED;

    switch( KindOfType( aItem->Type() ) )
    {
    case IN_PLACE_TEXT_KIND::FIELD:
        return applyToField( aCommit, aScreen, static_cast<SCH_FIELD*>( aItem ), aEnteredText, aSheetPath, aFrame,
                             aError );

    case IN_PLACE_TEXT_KIND::LABEL:
        return applyToLabel( aCommit, aScreen, static_cast<SCH_LABEL_BASE*>( aItem ), aEnteredText, aError );

    case IN_PLACE_TEXT_KIND::SHEET_PIN:
        return applyToSheetPin( aCommit, aScreen, static_cast<SCH_SHEET_PIN*>( aItem ), aEnteredText, aError );

    case IN_PLACE_TEXT_KIND::PLAIN_TEXT:
        return applyToText( aCommit, aScreen, static_cast<SCH_TEXT*>( aItem ), aEnteredText );

    default: return IN_PLACE_TEXT_RESULT::REJECTED;
    }
}
