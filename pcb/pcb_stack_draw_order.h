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

#ifndef PCB_STACK_DRAW_ORDER_H
#define PCB_STACK_DRAW_ORDER_H

#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

#include <layer_ids.h>
#include <lseq.h>
#include <lset.h>

/**
 * The draw order that follows the board's layer stack (Altium-style note, #pcb-views), as Altium draws it: the overlays
 * and the solder mask over the copper, the active copper layer over the other copper layers, which follow in stack order
 * from the side being viewed. It needs no window: it says which view layers go in which order, and the canvas applies it.
 */

/// The values of the stack draw order setting: on by default, or explicitly off, or explicitly on.
enum STACK_DRAW_ORDER_SETTING
{
    STACK_DRAW_ORDER_DEFAULT = -1,
    STACK_DRAW_ORDER_OFF = 0,
    STACK_DRAW_ORDER_ON = 1
};

/**
 * Whether the stack draw order is used: it is, unless the setting is stored as off.
 */
bool IsStackDrawOrderOn( int aSetting );

/**
 * The layer classes of Altium's Layer Drawing Order (Altium 21.7.2, Preferences > PCB Editor > Display, read 2026-12-03).
 * The order works on classes and not on single layers. Top and Bottom name the side toward the viewer and the side away
 * from it, so the order means the same seen from above and flipped.
 *
 * Multi Layer, Connect Layer, Drill Guide, Drill Drawing and Visible Grids own no board layer here: KiCad draws what they
 * stand for (through-hole pads and vias, ratsnest lines, drill symbols, the grid) in groups of its own, so they keep a
 * place in the list, and the saved order, but moving one changes no layer's place.
 */
enum class LAYER_DRAWING_CLASS
{
    MULTI_LAYER,
    TOP_OVERLAY,
    BOTTOM_OVERLAY,
    CONNECT_LAYER,
    CURRENT_LAYER,
    SIGNAL_LAYERS,
    TOP_PASTE,
    BOTTOM_PASTE,
    TOP_SOLDER_MASK,
    BOTTOM_SOLDER_MASK,
    INTERNAL_PLANE_LAYERS,
    DRILL_GUIDE,
    KEEP_OUT_LAYER,
    MECHANICAL_LAYERS,
    DRILL_DRAWING,
    VISIBLE_GRIDS
};

/// The classes in the order Altium ships them, nearest the viewer first: what Default restores
const std::vector<LAYER_DRAWING_CLASS>& DefaultLayerDrawingOrder();

/// The text the list shows for a class
wxString LayerDrawingClassLabel( LAYER_DRAWING_CLASS aClass );

/// The text a class is saved under: lower case with underscores, and never translated
wxString LayerDrawingClassKey( LAYER_DRAWING_CLASS aClass );

/**
 * The order to use for a saved list of class keys. An unknown key and a repeated one are dropped, and a class the list
 * lacks goes in after the class that follows it in the default order, so a file written before a class existed, or
 * edited by hand, still gives every class one place. An empty list is the default order.
 */
std::vector<LAYER_DRAWING_CLASS> LayerDrawingOrderFromKeys( const std::vector<wxString>& aKeys );

/// The keys to save for an order
std::vector<wxString> LayerDrawingOrderToKeys( const std::vector<LAYER_DRAWING_CLASS>& aOrder );

/**
 * Move the class at an index one place nearer the viewer. A class already first stays.
 *
 * @return the class's new index.
 */
size_t PromoteLayerDrawingClass( std::vector<LAYER_DRAWING_CLASS>& aOrder, size_t aIndex );

/**
 * Move the class at an index one place farther from the viewer. A class already last stays.
 *
 * @return the class's new index.
 */
size_t DemoteLayerDrawingClass( std::vector<LAYER_DRAWING_CLASS>& aOrder, size_t aIndex );

/**
 * The board layers of the draw order, nearest the viewer first, from Altium's shipped Layer Drawing Order (read from
 * Altium 21.7.2 on 2026-11-28): the silkscreen layers, the viewing side's first; the active layer, whatever it is
 * (Altium's Current Layer), unless it is a silkscreen; the other copper layers in stack order from the viewing side (the
 * top down, the bottom up when flipped; Altium lists its signal layers as one entry); the paste layers and then the mask
 * layers, the viewing side's first in each pair; the viewing side's fabrication, courtyard and adhesive layers and the
 * other side's; Edge.Cuts and the margin (Altium's Keep Out); and the mechanical, comment, user and Eco layers.
 *
 * The classes decide the order: each class puts its layers in at its place in the list, and a layer a class has
 * already put in stays where it went. Signal Layers are the copper layers and Internal Plane Layers are those of them in
 * @p aPlaneLayers, which a class earlier in the list can put ahead of the rest.
 *
 * @param aCopperLayerCount the board's copper layer count, 2 or more.
 * @param aActiveLayer the layer being edited.
 * @param aIsFlipped the board is viewed from the bottom.
 * @param aClassOrder the classes, nearest the viewer first; the default order when omitted.
 * @param aPlaneLayers the copper layers the board makes planes (its power layers).
 */
std::vector<PCB_LAYER_ID> StackLayersNearestFirst( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped,
                                                   const std::vector<LAYER_DRAWING_CLASS>& aClassOrder = {},
                                                   const LSET&                             aPlaneLayers = LSET() );

/**
 * The view layers that draw with one board layer in the stack, nearest the viewer first: for copper its net names, pad
 * and via copper, clearance, point and zone sub-layers, for a technical layer its zone sub-layer.
 */
std::vector<int> StackLayerGroup( PCB_LAYER_ID aLayer );

/**
 * The view layers of the stack in drawing order, nearest the viewer first, each board layer followed by its sub-layers.
 * The caller gives the slots these take in the view's layer table to them in this order.
 *
Nothing is returned when the setting is off, so a caller that applies the result applies nothing and
 * the canvas keeps KiCad's fixed order.
 *
 * @param aCopperLayerCount the board's copper layer count.
 * @param aActiveLayer the layer being edited.
 * @param aIsFlipped the board is viewed from the bottom.
 * @param aSetting the stored stack draw order setting.
 * @param aClassOrder the classes, nearest the viewer first; the default order when omitted.
 * @param aPlaneLayers the copper layers the board makes planes.
 */
std::vector<int> StackDrawOrder( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped, int aSetting,
                                 const std::vector<LAYER_DRAWING_CLASS>& aClassOrder = {},
                                 const LSET&                             aPlaneLayers = LSET() );

#endif // PCB_STACK_DRAW_ORDER_H
