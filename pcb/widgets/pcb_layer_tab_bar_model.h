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

#ifndef PCB_LAYER_TAB_BAR_MODEL_H
#define PCB_LAYER_TAB_BAR_MODEL_H

#include <vector>

#include <wx/string.h>

#include <layer_ids.h>
#include <lseq.h>
#include <lset.h>

/**
 * The decisions behind the layer tab bar that need no window (Altium-style note, #pcb-views): which tabs there are and
 * in what order, whether the bar is shown, and what each right-click command does to the visible layers. The widget
 * asks these on every repaint and keeps nothing of the answers.
 */

/**
 * The layers that get a tab, in stack order: the copper layers from top to bottom, then the paired technical layers
 * (silkscreen, mask, paste, adhesive, courtyard and fabrication, each front then back), then Edge.Cuts, the margin
 * and the user layers in layer order.
 *
 * @param aVisible the layers drawn now.
 * @param aEnabled the layers the board has, so a layer the board does not have gets no tab even if it is marked visible.
 */
std::vector<PCB_LAYER_ID> LayerTabOrder( const LSET& aVisible, const LSET& aEnabled );

/// The values of the layer tab bar setting: on by default, or explicitly off, or explicitly on.
enum LAYER_TAB_BAR_SETTING
{
    LAYER_TAB_BAR_DEFAULT = -1,
    LAYER_TAB_BAR_OFF = 0,
    LAYER_TAB_BAR_ON = 1
};

/**
 * Whether the bar is shown: it is, unless the setting is stored as off.
 */
bool IsLayerTabBarShown( int aSetting );

/// The value to store when the View menu item is chosen: the opposite of what is showing now, stored explicitly.
int ToggledLayerTabBarSetting( int aSetting );

/// The groups of layers the Hide Layers and Show Layers submenus act on (Altium-style note, #pcb-views).
enum class LAYER_TAB_SET
{
    COPPER,
    SILKSCREEN,
    MASK,
    PASTE,
    MECHANICAL, ///< fabrication, courtyard and adhesive
    KEEP_OUT,   ///< Edge.Cuts and the margin
    USER        ///< the drawing, comment, Eco and numbered user layers
};

/// Every set in the order the submenus list them
const std::vector<LAYER_TAB_SET>& AllLayerTabSets();

/// The menu label of a set, in the plural: "Copper Layers"
wxString LayerTabSetLabel( LAYER_TAB_SET aSet );

/// The layers of the board that belong to a set
LSET LayerTabSetLayers( LAYER_TAB_SET aSet, const LSET& aEnabled );

/// The three groups the Layer Tabs options turn the color boxes of on and off, as Altium Designer names them
enum class LAYER_TAB_GROUP
{
    ELECTRICAL, ///< the copper set
    MECHANICAL, ///< the fabrication, courtyard and adhesive set and the user set
    OTHER       ///< the silkscreen, solder mask, solder paste, and board outline and margin sets
};

/// The group a layer belongs to, made of the sets above
LAYER_TAB_GROUP LayerTabGroup( PCB_LAYER_ID aLayer );

/// The right-click commands that change which layers are visible. Choosing a preset is not one of them.
enum class LAYER_TAB_COMMAND
{
    HIDE_THIS_LAYER,
    SHOW_ALL_LAYERS,
    SHOW_ONLY_COPPER_LAYERS,
    HIDE_SET, ///< hide every layer of a set
    SHOW_SET  ///< show every layer of a set, leaving the rest as they are
};

/**
 * The visible layers after a command.
 *
 * @param aLayer the tab that was right-clicked; only HIDE_THIS_LAYER reads it.
 * @param aSet the set HIDE_SET and SHOW_SET act on; no other command reads it.
 */
LSET ApplyLayerTabCommand( LAYER_TAB_COMMAND aCommand, PCB_LAYER_ID aLayer, const LSET& aVisible, const LSET& aEnabled,
                           LAYER_TAB_SET aSet = LAYER_TAB_SET::COPPER );

/// How much of a layer's name its tab shows, as the right-click menu offers and the settings store
enum class LAYER_NAME_LENGTH
{
    SHORT = 0,
    MEDIUM = 1,
    LONG = 2
};

/// The stored value as a length: anything out of range reads as the long names, which the tabs always had
LAYER_NAME_LENGTH LayerNameLengthFromSetting( int aSetting );

/**
 * The layer's number in the board's stack: the copper layers first, from the front, then the other layers in the order
 * of their tabs, counted over every layer the board has so that hiding a layer renumbers nothing.
 *
 * @return the number from 1, or 0 for a layer the board does not have.
 */
int LayerTabNumber( PCB_LAYER_ID aLayer, const LSET& aEnabled );

/**
 * The text of a tab.
 *
 * Long is the name the board gives the layer, which the user may have set. Medium is KiCad's standard name for it
 * ("F.SilkS", "In1.Cu"). Short drops the rest to a few letters ("F.Silk", "In1", "Edge").
 *
 * @param aBoardName the name the board gives the layer.
 * @param aNumber the layer's number, shown in square brackets before the name; 0 shows none.
 */
wxString LayerTabLabel( PCB_LAYER_ID aLayer, const wxString& aBoardName, LAYER_NAME_LENGTH aLength, int aNumber );

/**
 * The layer to make active when the active layer is hidden: the next tab, or the one before when it was the last, or
 * UNDEFINED_LAYER when no other tab is left.
 */
PCB_LAYER_ID LayerToActivateAfterHiding( PCB_LAYER_ID aHidden, const LSET& aVisible, const LSET& aEnabled );

/**
 * The layer a step of the layer keys (numpad plus and minus idle) reaches: the next or the previous tab of the bar,
 * which is every visible layer in stack order, copper or not, wrapping at the ends. A hidden layer is never reached.
 *
 * @param aActive the active layer. When it is not among the tabs (it is hidden) a step forward reaches the first tab and
 *                a step back the last.
 * @param aStep   +1 for the next layer, -1 for the previous one.
 * @return the layer reached, or UNDEFINED_LAYER when no layer is visible.
 */
PCB_LAYER_ID SteppedVisibleLayer( PCB_LAYER_ID aActive, int aStep, const LSET& aVisible, const LSET& aEnabled );

#endif // PCB_LAYER_TAB_BAR_MODEL_H
