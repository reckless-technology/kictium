/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#ifndef EXPORT_IDF_H
#define EXPORT_IDF_H

#include <memory>
#include <math/vector2d.h>
#include <map>

#include <wx/string.h>

#include <geometry/shape_line_chain.h>

class BOARD;
class EXTRUDED_3D_BODY;
class PCB_3D_BODY;
class IDF3_BOARD;
class IDF3_COMP_OUTLINE;
class JOB_EXPORT_PCB_IDF;
class FILENAME_RESOLVER;
class REPORTER;


class IDF_EXPORTER
{
public:
    explicit IDF_EXPORTER( BOARD* aBoard, FILENAME_RESOLVER* aResolver, JOB_EXPORT_PCB_IDF* aSettings,
                           REPORTER* aReporter = nullptr );

    /**
     * Generate IDFv3 compliant board (*.emn) and library (*.emp) files for @p aPcb.
     *
     * Headless-friendly core of the IDF exporter. @p aResolver locates 3D model files and must be
     * non-null; the GUI passes the project resolver while non-GUI callers may pass a bare resolver.
     * On failure the routine returns false and, when @p aErrorMsg is non-null, stores a
     * human-readable message rather than showing a dialog.
     */
    bool Export( const wxString& aFullFileName ) const;

private:
    VECTOR2D getOrigin() const;

    /// Exports the given footprint to an in-progress IDF file
    void exportFootprint( FOOTPRINT* aFootprint, IDF3_BOARD& aIDFBoard ) const;

    /**
     * Exports any explicit IDF models attached to a footprint to an in-progress IDF file
     * @return true if one or more models was found and exported
     */
    bool exportFootprintIdfModels( FOOTPRINT* aFootprint, IDF3_BOARD& aIDFBoard ) const;

    /**
     * Generate an IDF component outline from a footprint's extruded 3D body, if possible
     *
     * @param aBodyItem gives the outline; null takes the footprint's courtyard, layers or pads
     * @param aBody gives the height and transform
     * @param aNameSuffix sets the geometry name of a further body apart from the footprint's first
     */
    IDF3_COMP_OUTLINE* createOutlineFromExtrudedBody( const FOOTPRINT* aFootprint, IDF3_BOARD& aIDFBoard,
                                                      const PCB_3D_BODY* aBodyItem, const EXTRUDED_3D_BODY& aBody,
                                                      const std::string& aNameSuffix ) const;

    /// Returns the largest extent in Z of the footprint's visible 3D models, in IU
    int getMaxModelHeight( FOOTPRINT* aFootprint ) const;

    BOARD*              m_board = nullptr;
    FILENAME_RESOLVER*  m_resolver = nullptr;
    JOB_EXPORT_PCB_IDF* m_settings = nullptr;
    REPORTER*           m_reporter = nullptr;

    std::unique_ptr<JOB_EXPORT_PCB_IDF> m_defaultSettings;

    /**
     * Each extruded library entry's outline as drawn with its footprint unturned, which footprints of one shape have
     * in common at any angle; the written outline of a curve depends on the angle it was first drawn at.
     */
    mutable std::map<const IDF3_COMP_OUTLINE*, SHAPE_LINE_CHAIN> m_entryShapes;
};

#endif // EXPORT_IDF_H
