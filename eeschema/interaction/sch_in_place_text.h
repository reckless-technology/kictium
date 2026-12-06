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

#ifndef SCH_IN_PLACE_TEXT_H
#define SCH_IN_PLACE_TEXT_H

#include <wx/string.h>
#include <core/typeinfo.h>

class EDA_ITEM;
class SCH_COMMIT;
class SCH_EDIT_FRAME;
class SCH_FIELD;
class SCH_ITEM;
class SCH_SCREEN;
class SCH_SHEET_PATH;


/// What an item's text is, for editing it in place on the schematic canvas.
enum class IN_PLACE_TEXT_KIND
{
    NOT_EDITABLE, ///< The item has no text that is edited in place; it keeps its dialog
    FIELD,        ///< A field of a symbol, a sheet or a label
    LABEL,        ///< A local, global or hierarchical label
    SHEET_PIN,    ///< A sheet pin
    PLAIN_TEXT    ///< A single-line text item
};


/// How applying the text typed into an in-place editor ended.
enum class IN_PLACE_TEXT_RESULT
{
    CHANGED,   ///< The item was staged in the commit with its new text
    UNCHANGED, ///< The text is the one the item showed; nothing was staged
    REJECTED   ///< The text is not allowed for the item; nothing was staged
};


/**
 * The model of editing the text of a schematic item in place, on the canvas: which items can be, the text the box
 * starts with, and the commit of the text typed. The box itself, with its keys and its position, is
 * SCH_IN_PLACE_EDITOR.
 *
 * Every function here follows what the item's dialog does with the same text, so an annotation, a derived value or
 * a connection comes out the same either way. The commit is staged in a SCH_COMMIT the caller owns and pushes once,
 * so one edit is one undo step; cancelling is not calling Apply().
 */
class SCH_IN_PLACE_TEXT
{
public:
    /// What kind of in-place text an item of \a aType is, by type alone. A field is FIELD whatever its parent.
    static IN_PLACE_TEXT_KIND KindOfType( KICAD_T aType );

    /**
     * Whether \a aItem is edited in place. Its type must be one of the kinds above, and then:
     *  - a field must belong to a symbol, a sheet or a label, and not be a sheet's file name (which the sheet's
     *    dialog keeps, since it names a file) or a global label's intersheet references (which are computed), and a
     *    power symbol's footprint field is not edited either, as the "edit footprint" command refuses it;
     *  - the text must be a single line, since a multi-line text keeps its dialog.
     */
    static bool IsEditable( const EDA_ITEM* aItem );

    /**
     * The field F2 edits in place when \a aItem, the only item selected, is a symbol: its value field. The symbol is
     * selected, not the field, whenever the value is drawn inside its body, and the click that selects it cannot name
     * the field.
     *
     * @return the value field, or nullptr when \a aItem is not a symbol, or its value field is hidden, empty or not
     *         edited in place, so that there is no text on the canvas to put the box over.
     */
    static SCH_FIELD* ValueFieldToEdit( EDA_ITEM* aItem );

    /// The text the editor starts with: what the item's dialog shows for it.
    static wxString InitialText( const SCH_ITEM* aItem );

    /// The title of the undo step an edit of \a aItem makes.
    static wxString Caption( const SCH_ITEM* aItem );

    /**
     * Stage the edit of \a aItem to \a aEnteredText in \a aCommit, in \a aScreen.
     *
     * The text goes through the checks and conversions of the item's dialog: a reference is validated and kept as a
     * base, a field is validated by its kind, a label or sheet pin may not be empty, a label's text is escaped, and
     * the cross-references of text variables are converted. Where the dialog also brings the other units of a
     * symbol's package along (value, footprint and datasheet), so does this.
     *
     * @param aSheetPath is the sheet being edited.
     * @param aFrame is the schematic frame, for what the dialog asks of it (the other units, the sheet navigator); it
     *               may be null.
     * @param aError receives the message the dialog would show, when the result is REJECTED.
     * @return CHANGED when the item was staged, UNCHANGED when \a aEnteredText is what InitialText() gave, and
     *         REJECTED, with \a aCommit untouched, when the text may not be used.
     */
    static IN_PLACE_TEXT_RESULT Apply( SCH_COMMIT& aCommit, SCH_SCREEN* aScreen, SCH_ITEM* aItem,
                                       const wxString& aEnteredText, SCH_SHEET_PATH* aSheetPath, SCH_EDIT_FRAME* aFrame,
                                       wxString* aError );

    /**
     * Set a field's text on the symbol or sheet that owns it, which keeps it per sheet path and variant, and return
     * whether that did it. A symbol's reference is the user reference of \a aSheetPath. False means the field
     * keeps its text itself and the caller sets it. Shared with the field dialog, so both do the same.
     */
    static bool SetFieldTextOnParent( SCH_FIELD* aField, const wxString& aText, const SCH_SHEET_PATH* aSheetPath );

    /**
     * Bring the other units of a symbol's package along with an edit of its value, footprint or datasheet field, each
     * staged in \a aCommit. Only an annotated symbol has other units. \a aFrame, which may be null, is only told to
     * redraw them. Shared with the field dialog.
     */
    static void SyncOtherUnits( SCH_COMMIT* aCommit, SCH_EDIT_FRAME* aFrame, SCH_FIELD* aField, const wxString& aText,
                                const SCH_SHEET_PATH* aSheetPath );
};

#endif // SCH_IN_PLACE_TEXT_H
