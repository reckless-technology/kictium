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
#ifndef POUR_PLACEMENT_ROWS_H
#define POUR_PLACEMENT_ROWS_H

#include <functional>
#include <optional>
#include <set>
#include <vector>

#include <wx/arrstr.h>
#include <wx/string.h>

#include <layer_ids.h>
#include <widgets/document_properties.h>
#include <widgets/pour_fill_properties.h>

class BOARD;
class ZONE;

/// The name a new pour takes before the board makes it unique among its zones: "Polygon Pour", translated.
wxString PourDefaultName();

/// The group of a paused pour's rows, and the keys of the rows above the fill rows, which the UI cases name.
namespace POUR_PLACEMENT_KEYS
{
inline const wxString GROUP = wxS( "Polygon Pour" );
inline const wxString NET = wxS( "pourNet" );
inline const wxString LAYER = wxS( "pourLayer" );
inline const wxString NAME = wxS( "pourName" );
} // namespace POUR_PLACEMENT_KEYS

/// What a paused pour can be put on, each list in the order of its choices.
struct POUR_PLACEMENT_CHOICES
{
    std::vector<int>          netCodes; ///< No Net first, then every other net in order of name
    wxArrayString             netNames;
    std::vector<PCB_LAYER_ID> layers;     ///< the board's enabled copper layers, front to back
    wxArrayString             layerNames; ///< as the board names them
};

POUR_PLACEMENT_CHOICES PourPlacementChoices( const BOARD& aBoard );

/**
 * The net a paused pour shows: the net of the pour being placed; before its first corner, the net chosen while paused;
 * with none chosen, the lowest highlighted net; and with none highlighted, No Net.
 */
int PourPlacementNet( const ZONE* aPourBeingPlaced, const std::optional<int>& aChosenNet,
                      const std::set<int>& aHighlightedNets );

/// Where a paused pour's rows read and write. The pointers and functions must outlive the rows.
struct POUR_PLACEMENT_STORES
{
    std::function<ZONE*()>              pourBeingPlaced; ///< null before the first corner
    std::function<std::set<int>()>      highlightedNets;
    std::optional<int>*                 chosenNet = nullptr; ///< the net the next pour takes
    std::function<PCB_LAYER_ID()>       activeLayer;         ///< the editor's current layer
    std::function<void( PCB_LAYER_ID )> setActiveLayer;
    PCB_LAYER_ID*                       layer = nullptr; ///< the layer the next pour goes on
    wxString*                           name = nullptr;  ///< the name the next pour takes
    POUR_FILL_STORES                    fill;
};

/**
 * Keep what a paused pour has chosen on the board when the board changed under the pause (#906): a chosen net the board
 * no longer has becomes No Net, and a chosen layer that is no longer one of \a aChoices' copper layers becomes the
 * first of them. The pour being placed, if any, follows, so it never takes a net or a layer the board does not have.
 * \a aChoices must be the board's as it is now. Return true when anything changed.
 */
bool KeepPourPlacementOnBoard( const POUR_PLACEMENT_CHOICES& aChoices, const POUR_PLACEMENT_STORES& aStores );

/**
 * A paused pour's rows: Net, Layer and Name, then the fill rows. Choosing a net, a layer or a name sets it for the pour
 * being placed, if any, and for the pours after it; choosing a layer also makes it the editor's current layer, as in
 * Altium. A choice index out of range is ignored.
 */
DOCUMENT_PROPERTIES BuildPourPlacementRows( const POUR_PLACEMENT_CHOICES& aChoices,
                                            const POUR_PLACEMENT_STORES&  aStores );

#endif // POUR_PLACEMENT_ROWS_H
