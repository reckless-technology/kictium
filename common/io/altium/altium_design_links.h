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

#ifndef ALTIUM_DESIGN_LINKS_H_
#define ALTIUM_DESIGN_LINKS_H_

#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

#include <kiid.h>

#include <wx/string.h>

/*
 * What ties the documents of an Altium design together. Every sheet symbol and every part has an id of eight capital
 * letters; a part in the design is named by the ids of the sheet symbols down to its sheet and its own, as
 * "\SYMBOL\PART". The board names the schematic's parts so, and the project's .Annotation file gives each copy of a
 * repeated sheet its own designators by the same names.
 */

/// True for an id in Altium's form, eight capital letters
bool IsAltiumId( const wxString& aId );

/// The KIID that stands for an Altium id, from which AltiumIdOfKiid() reads the id back
KIID AltiumIdToKiid( const wxString& aId );

/// The Altium id a KIID was made from, if it was made from one
std::optional<std::string> AltiumIdOfKiid( const KIID& aKiid );

/**
 * True for the id of a sheet symbol on the sheet which the export puts above the top-level sheets of a design that has
 * several, as Altium compiles one top sheet only. The import knows that sheet by these ids, and takes it away again.
 */
bool IsAltiumTopSheetId( const wxString& aId );


/**
 * The footprint path for a board's SOURCEUNIQUEID. One made of Altium ids becomes the ids' KIIDs level by level, as
 * the schematic import gives them to its sheets and symbols. Another stays one id below the sheet path.
 */
KIID_PATH AltiumFootprintPath( const wxString& aSourceUniqueId, const wxString& aSheetPath );


/// The ids of the sheet symbols and parts of a design, no two of them alike
class ALTIUM_UNIQUE_IDS
{
public:
    ALTIUM_UNIQUE_IDS() = default;

    /**
     * An object keeps the Altium id it was imported with; the others get one made from their KIID, the same at every
     * export. Where two would be alike, the later in the order of the KIIDs gets another.
     */
    explicit ALTIUM_UNIQUE_IDS( const std::vector<KIID>& aObjects );

    /// Give each of the top-level sheets of a design that has several the id of its symbol on the sheet above them
    void AddTopSheets( const std::vector<KIID>& aSheets );

    /// True for a top-level sheet which has a symbol above it, whose id is then part of the paths below it
    bool IsTopSheet( const KIID& aSheet ) const { return m_tops.count( aSheet ) > 0; }

    /// The id of an object, one of those given or not
    std::string IdOf( const KIID& aObject ) const;

private:
    std::map<KIID, std::string> m_ids;
    std::set<KIID>              m_tops;
};


/// What a part's component has in the schematic documents, which its component on the board has to have too
struct ALTIUM_PART_SOURCE
{
    wxString                                   m_library;           ///< of its symbol, "Nickname.SchLib", or empty
    wxString                                   m_symbol;            ///< the symbol's name in that library
    wxString                                   m_description;       ///< the component's
    int                                        m_componentKind = 0; ///< Altium's ComponentKind
    std::vector<std::pair<wxString, wxString>> m_parameters;        ///< name and value, as the documents have them
};


/// The parts of a schematic as its board names them, each with the name Altium knows the part by
struct ALTIUM_BOARD_LINKS
{
    /// A footprint's path, whichever unit of the part it names, to the part's SOURCEUNIQUEID
    std::map<wxString, wxString> m_parts;

    /// The nets which the schematic's export writes under other names, from the board's name to that (#1349)
    std::map<wxString, wxString> m_netNames;

    /// By SOURCEUNIQUEID
    std::map<wxString, ALTIUM_PART_SOURCE> m_sources;

    /// As text, to pass from the schematic's half of the program to the board's
    std::string ToText() const;

    static ALTIUM_BOARD_LINKS FromText( const std::string& aText );
};


/// One part, or one unit of a part, in the .Annotation file of a project
struct ALTIUM_ANNOTATION_ENTRY
{
    wxString m_logicalDesignator; ///< as the sheet's document has it
    int      m_unit = 1;
    wxString m_documentName;
    wxString m_channelName;        ///< the name of the sheet symbol
    wxString m_uniqueId;           ///< "\SYMBOL\PART"
    wxString m_physicalDesignator; ///< of this copy
};


/// The text of a .Annotation file
std::string AltiumAnnotationText( const std::vector<ALTIUM_ANNOTATION_ENTRY>& aEntries );

/// The entries of a .Annotation file which have a unique id and a physical designator
std::vector<ALTIUM_ANNOTATION_ENTRY> ParseAltiumAnnotation( const wxString& aText );

#endif // ALTIUM_DESIGN_LINKS_H_
