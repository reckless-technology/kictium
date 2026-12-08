/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#ifndef PCB_MEASURE_TAGS_H
#define PCB_MEASURE_TAGS_H

#include <functional>
#include <vector>

#include <eda_units.h>
#include <gal/color4d.h>
#include <view/view_item.h>

#include <tools/pcb_measure_model.h>


/**
 * The tags the measuring commands leave on the board (issue 302): a line with its length, and for a distance the two
 * dimension tags of its X and Y parts. They stay until #Clear is called, which Shift+C does, across commands. A tag's
 * text is made when it is drawn, in the units the editor has then, so Q changes it with everything else.
 *
 * The line tag and the dimension tags differ from each other and from the canvas background by luminance
 * (#MeasureTagColors, read from the view's painter when they are drawn), and each label sits on a plate of the
 * background's color so that it reads over copper.
 */
class PCB_MEASURE_TAGS : public KIGFX::VIEW_ITEM
{
public:
    PCB_MEASURE_TAGS();

    void Add( const std::vector<MEASURE_TAG>& aTags );
    void Clear();
    bool IsEmpty() const { return m_tags.empty(); }

    const std::vector<MEASURE_TAG>& Tags() const { return m_tags; }

    /// Where the units come from when a tag is drawn: the editor's, so that Q changes the tags with the rest
    void SetUnitsProvider( std::function<EDA_UNITS()> aProvider ) { m_unitsProvider = std::move( aProvider ); }

    // VIEW_ITEM
    wxString         GetClass() const override { return wxS( "PCB_MEASURE_TAGS" ); }
    const BOX2I      ViewBBox() const override;
    void             ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;
    std::vector<int> ViewGetLayers() const override;
    double           ViewGetLOD( int aLayer, const KIGFX::VIEW* aView ) const override;

private:
    std::vector<MEASURE_TAG>   m_tags;
    std::function<EDA_UNITS()> m_unitsProvider;
};

#endif // PCB_MEASURE_TAGS_H
