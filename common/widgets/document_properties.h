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

#ifndef DOCUMENT_PROPERTIES_H
#define DOCUMENT_PROPERTIES_H

#include <functional>
#include <optional>
#include <set>
#include <vector>

#include <wx/arrstr.h>
#include <wx/string.h>

#include <eda_units.h>

/**
 * One row of the document-level property set the Properties panel shows when nothing is selected.
 *
 * A row does not own a value: its getter reads, and its setter writes, the real setting (the selection filter, the
 * grid, the snap options, the units), so the panel and the dialogs that edit the same setting always agree. The
 * values cross the panel boundary as plain C++ types, so the model that builds the rows can be tested with no window.
 */
struct DOCUMENT_PROPERTY
{
    enum class KIND
    {
        BOOL,   ///< A check box; @c getBool and @c setBool
        CHOICE, ///< One of @c choices; @c getIndex and @c setIndex
        LENGTH, ///< A length in internal units, shown and parsed in the user's units; @c getLength and @c setLength
        TEXT,   ///< Free text; @c getText and @c setText
        INFO    ///< Read-only text; read when the panel is rebuilt or refreshed in full, never polled on idle
    };

    /// How a CHOICE row is shown; the other kinds are always a cell of the grid
    enum class PRESENTATION
    {
        CELL,      ///< The grid's own cell, beside the label
        WIDE_LIST, ///< A drop-down across the whole row, so a long choice shows whole; the label is its name
        SEGMENTED  ///< One button per choice across the whole row, the chosen one pressed; the label is its name
    };

    KIND         kind = KIND::INFO;
    PRESENTATION presentation = PRESENTATION::CELL;
    wxString     group; ///< Untranslated category name
    wxString     key;   ///< Unique, stable name of the row
    wxString     label; ///< Translated label

    wxArrayString choices; ///< For CHOICE, the translated choices

    /// For a SEGMENTED row, the short form of each choice, shown in every segment once a full name no longer fits its
    /// own; empty, a name that does not fit is cut short. The full name stays in the tooltip and the accessible name.
    wxArrayString shortChoices;

    std::function<bool()>                  getBool;
    std::function<void( bool )>            setBool;
    std::function<int()>                   getIndex;
    std::function<void( int )>             setIndex;
    std::function<long long()>             getLength;
    std::function<void( long long )>       setLength;
    std::function<wxString()>              getText;
    std::function<void( const wxString& )> setText;

    /// For a TEXT row, whether a text may be set; one that may not is not set, and the info bar shows
    /// @c invalidTextMessage, as it shows "Invalid length." for a LENGTH row (#883). Empty, every text is set.
    std::function<bool( const wxString& )> isTextValid;
    wxString                               invalidTextMessage; ///< translated

    /// Whether the row is shown now, read each time the panel refreshes (a paused pour's Fill Style shows only its
    /// own fields); empty for a row always shown
    std::function<bool()> isShown;

    bool IsShown() const { return !isShown || isShown(); }

    /// @return true when the row is a control across the whole row rather than a label and a cell
    bool IsFullWidth() const { return kind == KIND::CHOICE && presentation != PRESENTATION::CELL; }

    /// @return true when the row cannot be edited
    bool IsReadOnly() const
    {
        switch( kind )
        {
        case KIND::BOOL: return !setBool;
        case KIND::CHOICE: return !setIndex;
        case KIND::LENGTH: return !setLength;
        case KIND::TEXT: return !setText;
        case KIND::INFO: return true;
        }

        return true;
    }

    static DOCUMENT_PROPERTY Bool( const wxString& aGroup, const wxString& aKey, const wxString& aLabel,
                                   std::function<bool()> aGet, std::function<void( bool )> aSet )
    {
        DOCUMENT_PROPERTY row;
        row.kind = KIND::BOOL;
        row.group = aGroup;
        row.key = aKey;
        row.label = aLabel;
        row.getBool = std::move( aGet );
        row.setBool = std::move( aSet );
        return row;
    }

    static DOCUMENT_PROPERTY Choice( const wxString& aGroup, const wxString& aKey, const wxString& aLabel,
                                     const wxArrayString& aChoices, std::function<int()> aGet,
                                     std::function<void( int )> aSet )
    {
        DOCUMENT_PROPERTY row;
        row.kind = KIND::CHOICE;
        row.group = aGroup;
        row.key = aKey;
        row.label = aLabel;
        row.choices = aChoices;
        row.getIndex = std::move( aGet );
        row.setIndex = std::move( aSet );
        return row;
    }

    static DOCUMENT_PROPERTY Length( const wxString& aGroup, const wxString& aKey, const wxString& aLabel,
                                     std::function<long long()> aGet, std::function<void( long long )> aSet )
    {
        DOCUMENT_PROPERTY row;
        row.kind = KIND::LENGTH;
        row.group = aGroup;
        row.key = aKey;
        row.label = aLabel;
        row.getLength = std::move( aGet );
        row.setLength = std::move( aSet );
        return row;
    }

    static DOCUMENT_PROPERTY Text( const wxString& aGroup, const wxString& aKey, const wxString& aLabel,
                                   std::function<wxString()> aGet, std::function<void( const wxString& )> aSet )
    {
        DOCUMENT_PROPERTY row;
        row.kind = KIND::TEXT;
        row.group = aGroup;
        row.key = aKey;
        row.label = aLabel;
        row.getText = std::move( aGet );
        row.setText = std::move( aSet );
        return row;
    }

    /// A TEXT row that sets only a text \a aIsValid accepts, and otherwise shows \a aInvalidMessage
    static DOCUMENT_PROPERTY Text( const wxString& aGroup, const wxString& aKey, const wxString& aLabel,
                                   std::function<wxString()> aGet, std::function<void( const wxString& )> aSet,
                                   std::function<bool( const wxString& )> aIsValid, const wxString& aInvalidMessage )
    {
        DOCUMENT_PROPERTY row = Text( aGroup, aKey, aLabel, std::move( aGet ), std::move( aSet ) );
        row.isTextValid = std::move( aIsValid );
        row.invalidTextMessage = aInvalidMessage;
        return row;
    }

    static DOCUMENT_PROPERTY Info( const wxString& aGroup, const wxString& aKey, const wxString& aLabel,
                                   std::function<wxString()> aGet )
    {
        DOCUMENT_PROPERTY row;
        row.kind = KIND::INFO;
        row.group = aGroup;
        row.key = aKey;
        row.label = aLabel;
        row.getText = std::move( aGet );
        return row;
    }
};

using DOCUMENT_PROPERTIES = std::vector<DOCUMENT_PROPERTY>;

/**
 * The length a LENGTH row's text means, in internal units, as the panel reads what is typed into the row (#879): the
 * number the text starts with, in \a aUnits unless a unit follows it, as EDA_UNIT_UTILS::UI::DoubleValueFromString
 * reads it. Nothing when the text starts with no number (that function reads such a text as 0, so a typo would set
 * the length to 0), and nothing for a length outside the range of an int, where every LENGTH row stores its value;
 * the board editor's own length fields refuse such a value too (UNIT_BINDER::Validate) rather than clamp it.
 */
std::optional<long long> DocumentLengthFromString( const EDA_IU_SCALE& aIuScale, EDA_UNITS aUnits,
                                                   const wxString& aText );

/**
 * The area a text means, in internal units squared, read as #DocumentLengthFromString reads a length (#883): the
 * number the text starts with, as an area in \a aUnits squared unless a unit follows it; nothing when the text starts
 * with no number, and nothing for an area outside the range of a long long, where a zone stores its areas.
 */
std::optional<long long> DocumentAreaFromString( const EDA_IU_SCALE& aIuScale, EDA_UNITS aUnits,
                                                 const wxString& aText );

/**
 * The panel finds a row by its key, so two rows that share one would read and write each other's values.
 * @return the first key that more than one of \a aRows uses, or an empty string when every key is unique.
 */
inline wxString FirstDuplicateDocumentKey( const DOCUMENT_PROPERTIES& aRows )
{
    std::set<wxString> keys;

    for( const DOCUMENT_PROPERTY& row : aRows )
    {
        if( !keys.insert( row.key ).second )
            return row.key;
    }

    return wxEmptyString;
}

/**
 * A read-only table the Properties panel shows below the document rows, under its own caption, e.g. the corners of a
 * pour being placed (#760). Its rows are read each time the panel is rebuilt or refreshed in full.
 */
struct DOCUMENT_TABLE
{
    wxString                                            title;   ///< Translated caption
    wxString                                            key;     ///< Unique, stable name, which the tests name
    std::vector<wxString>                               columns; ///< Translated column headings
    std::function<std::vector<std::vector<wxString>>()> getRows; ///< Each row's cells, one per column

    bool IsEmpty() const { return columns.empty(); }
};

#endif // DOCUMENT_PROPERTIES_H
