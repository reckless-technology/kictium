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

#ifndef VIA_TYPE_CHOICE_H
#define VIA_TYPE_CHOICE_H

#include <optional>
#include <vector>

#include <kiid.h>
#include <layer_ids.h>
#include <pcb_track_types.h>

class BOARD;
class BOARD_STACKUP;
class NETINFO_ITEM;


/// The layer change a via on the cursor makes: set where the via is put on the cursor, and read by `6` and `8`
struct VIA_LAYER_CHANGE
{
    PCB_LAYER_ID routeLayer = UNDEFINED_LAYER; ///< the layer the route is on
    PCB_LAYER_ID from = UNDEFINED_LAYER;       ///< the via's first layer, which its size rules are judged on
    PCB_LAYER_ID to = UNDEFINED_LAYER;         ///< the via's other layer
};


/// A via's diameter and drill, in internal units
struct VIA_SIZES
{
    int diameter = 0; ///< the pad's diameter
    int drill = 0;    ///< the hole's diameter

    bool operator==( const VIA_SIZES& aOther ) const = default;
};

/**
 * The via types a route can change layer through, while a via is on the cursor (R10, #528): what `6` steps through and
 * `8` lists, as Altium's "all possible via types that could be used during that layer change".
 *
 * A through via always.  A blind via when one of the two layers is outside and the other inside, a buried via when both
 * are inside; between the two outside layers a through via is the only one.  A micro via when the stackup puts exactly
 * one dielectric between the two layers and it is not core, as the micro via checks of DRC have it.  The order is the
 * order `6` steps in: through, then blind or buried, then micro.
 *
 * @param aStackup the board's stackup, or its default one
 * @param aFrom the layer the route is on
 * @param aTo the layer the via takes it to
 * @return the possible types, through first
 */
std::vector<VIATYPE> PossibleViaTypes( const BOARD_STACKUP& aStackup, PCB_LAYER_ID aFrom, PCB_LAYER_ID aTo );


/**
 * The via types `6` and `8` offer for a via on the cursor.
 *
 * Through only when the via keeps the route on its layer, or when the via's two layers do not include the layer the
 * route is on (the router falls back to the layer pair when it has no other end to aim for, and a blind or micro via
 * between the pair's layers would not reach the route); otherwise PossibleViaTypes() between the via's layers.
 *
 * @param aStackup the board's stackup, or its default one
 * @param aChange where the route is and the layers the via was set up between
 * @param aStaysOnLayer whether the via keeps the route on its layer (`2`)
 * @return the types offered, through first
 */
std::vector<VIATYPE> ViaTypeChoices( const BOARD_STACKUP& aStackup, const VIA_LAYER_CHANGE& aChange,
                                     bool aStaysOnLayer );


/**
 * The type of the via a layer change puts on the cursor (#1109).
 *
 * A command that names its type keeps it.  A layer change while routing names none: it takes the type chosen with `6`
 * or `8`, where the change allows it, blind and buried being one choice whose name follows from the layers.  Where it
 * does not, or with no choice made, the via is a through via; the choice is the caller's to keep for later changes.
 *
 * @param aStackup the board's stackup, or its default one
 * @param aChange where the route is and the layers the via joins
 * @param aCommandType the type the command names, or none for a layer change while routing
 * @param aChosen the type chosen with `6` or `8`, if any
 * @return the via's type
 */
VIATYPE ViaTypeForLayerChange( const BOARD_STACKUP& aStackup, const VIA_LAYER_CHANGE& aChange,
                               std::optional<VIATYPE> aCommandType, std::optional<VIATYPE> aChosen );


/**
 * The via type last chosen with `6` or `8`, remembered for the board it was chosen on while that board is open (#1109).
 * It is not written anywhere, and another board, the same file opened again included, starts without one.
 */
class VIA_TYPE_MEMORY
{
public:
    void Choose( const BOARD& aBoard, VIATYPE aType );

    /// The type chosen on @a aBoard, if any
    std::optional<VIATYPE> Chosen( const BOARD& aBoard ) const;

private:
    KIID                   m_board = niluuid; ///< the board object's own id, new for every board loaded
    std::optional<VIATYPE> m_type;
};


/**
 * The diameter and drill a via of @a aType takes: the rules' when the net class gives via sizes or the via is a micro
 * via, else the current via size.  The rules are judged on the via's first layer, the same layer whichever type is
 * asked for, so stepping `6` all the way round gives the via back the sizes it began with.
 *
 * @param aBoard the board, its design settings and rules
 * @param aType the via's type
 * @param aChange the layers the via was set up between
 * @param aNet the net being routed, or nullptr
 * @return the sizes
 */
VIA_SIZES ViaSizesForType( BOARD& aBoard, VIATYPE aType, const VIA_LAYER_CHANGE& aChange, NETINFO_ITEM* aNet );


/**
 * ViaSizesForType(), worked out again only when what it depends on changes: the type, the layers, the net or the
 * board's via size settings.  The routing line asks for the next via's sizes on every cursor move, and the rules it
 * evaluates cost too much for that (#1108).  Clear() it when the board or its rules change.
 */
class VIA_SIZES_CACHE
{
public:
    VIA_SIZES Get( BOARD& aBoard, VIATYPE aType, const VIA_LAYER_CHANGE& aChange, NETINFO_ITEM* aNet );

    void Clear() { m_key.reset(); }

    /// How many times the sizes were worked out, for the tests
    int Evaluations() const { return m_evaluations; }

private:
    struct KEY
    {
        const BOARD*        board = nullptr; ///< compared only, never read through
        VIATYPE             type = VIATYPE::THROUGH;
        PCB_LAYER_ID        from = UNDEFINED_LAYER;
        PCB_LAYER_ID        to = UNDEFINED_LAYER;
        const NETINFO_ITEM* net = nullptr; ///< compared only, never read through
        bool                isNetClassVia = false;
        int                 currentDiameter = 0;
        int                 currentDrill = 0;

        bool operator==( const KEY& aOther ) const = default;
    };

    std::optional<KEY> m_key;
    VIA_SIZES          m_sizes;
    int                m_evaluations = 0;
};


/**
 * The via type `6` steps to.
 *
 * @param aTypes the possible types, from PossibleViaTypes()
 * @param aCurrent the via's type now
 * @return the type after @a aCurrent in @a aTypes, round to the first; the first when @a aCurrent is not among them
 */
VIATYPE NextViaType( const std::vector<VIATYPE>& aTypes, VIATYPE aCurrent );

#endif // VIA_TYPE_CHOICE_H
