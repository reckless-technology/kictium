/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic document and the record vocabulary of
 * its sheet, wire, port and power port records, re-implemented here from reading its SchDoc writer.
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

#ifndef ALTIUM_SCHDOC_WRITER_H_
#define ALTIUM_SCHDOC_WRITER_H_

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <wx/string.h>

#include <io/altium/altium_design_links.h>
#include <io/altium/altium_project_file.h>

class ALTIUM_HARNESS_TYPES;
class SCH_ITEM;
class SCH_SCREEN;
class SCH_SHEET;
class SCH_SHEET_PATH;
class SCHEMATIC;


/**
 * Writes schematic sheets as Altium schematic documents (.SchDoc, "Protel for Windows - Schematic Capture Binary File
 * Version 5.0") and the project (.PrjPcb) that lists them.
 *
 * What is written is what SCH_IO_ALTIUM reads back: the sheet record, components with their pins, graphics,
 * designator, parameters and footprint, wires, buses, bus entries, junctions, net labels, power ports, ports, sheet
 * symbols with their entries, no-connect markers, text and text boxes, and the title block as sheet parameters. What a
 * sheet holds that has no record here is left out and counted in the omissions.
 */
class ALTIUM_SCHDOC_WRITER
{
public:
    struct OPTIONS
    {
        /**
         * The face of the document's fonts. Empty is Altium's system font, Arial: every font of the table is named, as
         * in Altium's own files, and the writer places text so that the importer, which draws it by the face's
         * metrics, puts it back where it was.
         */
        wxString m_fontFace;

        /**
         * True to write the drawing sheet, as KiCad has it loaded, into every document: its border as Altium's own
         * where it is one, and the rest, the title block among it, as the records of a template.
         */
        bool m_isDrawingSheetWritten = false;

        /**
         * True where the editor shows its grid, which each sheet then says as its own visible grid. KiCad keeps no
         * grid visibility in a schematic, so it is the editor's setting that stands for it.
         */
        bool m_isGridVisible = true;

        /**
         * The sheet's color as Altium's BGR integer. KiCad keeps no sheet background in a project (the editor's color
         * theme is the user's, not the design's) and the conversion from Altium does not record one, so nothing can
         * be inferred and the value is Altium's own default, cream.
         */
        int m_sheetColor = 16317695;

        /// The hot-spot grid, in units of 10 mil: Altium's own default, which most of its designs keep. Not kept by KiCad.
        int m_hotSpotGridSize = 4;
    };

    /// What was left out of a document, by kind, with how many
    using OMISSIONS = std::map<std::string, int>;

    ALTIUM_SCHDOC_WRITER() = default;
    explicit ALTIUM_SCHDOC_WRITER( const OPTIONS& aOptions ) :
            m_options( aOptions )
    {
    }

    /**
     * One sheet as the bytes of its compound file.
     *
     * @param aScreen is the sheet's drawing.
     * @param aPath is the sheet as the hierarchy reaches it: the designators and the page number come from it.
     * @param aSchematic gives the connection grid the importer places the sheet's origin by.
     * @param aSheetFiles names the document file of every sheet symbol's screen, by screen.
     * @param aIsFlat is true for a design in which only labels join the sheets: its global labels are then written as
     *                net labels, which Altium makes global by name, and not as ports.
     * @param aOmissions collects what the sheet holds that is not written.
     * @param aHarnessTypes collects the harness types of the sheet's group buses, for the project's .Harness file.
     * @param aAdded is what is drawn for these files alone, which the screen does not hold.
     * @throw IO_ERROR for a sheet that cannot be written.
     */
    std::vector<uint8_t> Serialize( const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath, const SCHEMATIC& aSchematic,
                                    const std::map<const SCH_SCREEN*, wxString>& aSheetFiles, bool aIsFlat,
                                    OMISSIONS* aOmissions = nullptr, ALTIUM_HARNESS_TYPES* aHarnessTypes = nullptr,
                                    const ALTIUM_UNIQUE_IDS* aIds = nullptr, const std::vector<SCH_ITEM*>& aAdded = {},
                                    const std::set<const SCH_ITEM*>& aNetLabels = {},
                                    const std::set<const SCH_ITEM*>& aLeftOut = {} ) const;

    /**
     * Write \a aRootSheet and every sheet below it, each once: the root at \a aRootFile, the others beside it, and
     * the project file beside the root, named after it.
     *
     * A design with sheets used more than once gets the .Annotation file of their copies' designators, listed too.
     * A design with group buses that cross sheets also gets the .Harness file of their types, listed in the project.
     *
     * @return the files written, the root first and the project last.
     * @throw IO_ERROR if a file cannot be written
     */
    std::vector<wxString> WriteHierarchy( const wxString& aRootFile, SCH_SHEET* aRootSheet, const SCHEMATIC& aSchematic,
                                          OMISSIONS*                            aOmissions = nullptr,
                                          ALTIUM_HARNESS_TYPES*                 aHarnessTypes = nullptr,
                                          std::vector<ALTIUM_ANNOTATION_ENTRY>* aAnnotations = nullptr ) const;

    /**
     * Write the sheet above the top-level sheets of a design that has several, as Altium compiles one top sheet only:
     * a sheet symbol without entries for each. Names which cross them are joined as they are without it.
     *
     * @param aTops are the top-level sheets, each with the name of its document.
     * @throw IO_ERROR if the file cannot be written
     */
    void WriteTopSheet( const wxString& aPath, const std::vector<std::pair<SCH_SHEET*, wxString>>& aTops,
                        SCHEMATIC& aSchematic ) const;

    /// Write the project's .Annotation file
    static void WriteAnnotationFile( const wxString& aPath, const std::vector<ALTIUM_ANNOTATION_ENTRY>& aEntries );

    /// Write the project's .Harness file
    static void WriteHarnessFile( const wxString& aPath, const ALTIUM_HARNESS_TYPES& aTypes );

    /// The text of the project (.PrjPcb) that lists \a aDocuments, the names of the .SchDoc files
    static std::string
    ProjectText( const std::vector<wxString>&           aDocuments,
                 const ALTIUM_PROJECT_FILE::ERC_LEVELS& aLevels = ALTIUM_PROJECT_FILE::ERC_LEVELS() );

    /**
     * The project's electrical rule levels as the schematic sets them: each rule KiCad has a severity for and Altium
     * a counterpart of (the unconnected pin) at the level that severity maps to. KiCad has no rule for a net of one
     * pin, so it is not here and keeps Altium's own level.
     */
    static ALTIUM_PROJECT_FILE::ERC_LEVELS ErcLevelsOf( const SCHEMATIC& aSchematic );

private:
    OPTIONS m_options;
};

#endif // ALTIUM_SCHDOC_WRITER_H_
