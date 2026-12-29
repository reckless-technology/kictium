/*
 * KiRouter - a push-and-(sometimes-)shove PCB router
 *
 * Copyright (C) 2013-2016 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * Author: Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef __PNS_KICAD_IFACE_H
#define __PNS_KICAD_IFACE_H

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <unordered_set>
#include <unordered_map>
#include <vector>

#include "pns_router.h"

#include <length_delay_calculation/length_delay_calculation.h>

class PNS_PCBNEW_RULE_RESOLVER;
class PNS_PCBNEW_DEBUG_DECORATOR;
class ROUTER_PREVIEW_ITEM;

class BOARD;
class BOARD_COMMIT;
class PCB_TEXT;
class PCB_DISPLAY_OPTIONS;
class PCB_TOOL_BASE;
class FOOTPRINT;
class PCB_BARCODE;
class PCB_DIMENSION_BASE;
class PAD;
class EDA_TEXT;
class LENGTH_DELAY_CALCULATION_ITEM;
class BOARD_ITEM;
class EDA_GROUP;

namespace PNS
{
class SIZES_SETTINGS;
}

namespace KIGFX
{
class VIEW;
}

class PNS_KICAD_IFACE_BASE : public PNS::ROUTER_IFACE
{
public:
    PNS_KICAD_IFACE_BASE();
    ~PNS_KICAD_IFACE_BASE() override;

    void EraseView() override {};
    void SetBoard( BOARD* aBoard );
    void SyncWorld( PNS::NODE* aWorld ) override;

    /**
     * Give @a aWorld the board's current design rules and keep its items: a new rule resolver, so no clearance or hull
     * cached under the old rules survives, and the worst clearance the rules now allow. The world holds nothing else
     * that the rules decide, so after a change to the rules alone this stands in for SyncWorld() (#491).
     */
    void SyncRules( PNS::NODE* aWorld );
    bool IsAnyLayerVisible( const PNS_LAYER_RANGE& aLayer [[maybe_unused]] ) const override { return true; };
    bool IsFlashedOnLayer( const PNS::ITEM* aItem, int aLayer ) const override;
    bool IsFlashedOnLayer( const PNS::ITEM* aItem, const PNS_LAYER_RANGE& aLayer ) const override;
    bool IsItemVisible( const PNS::ITEM* aItem [[maybe_unused]] ) const override { return true; };
    bool IsPNSCopperLayer( int aPNSLayer ) const override;
    bool IsKicadCopperLayer( PCB_LAYER_ID aPcbnewLayer ) const;
    void HideItem( PNS::ITEM* aItem [[maybe_unused]] ) override {}
    void DisplayItem( const PNS::ITEM* aItem [[maybe_unused]], int aClearance [[maybe_unused]],
                      bool aEdit [[maybe_unused]] = false, int aFlags [[maybe_unused]] = 0 ) override
    {
    }
    void DisplayPathLine( const SHAPE_LINE_CHAIN& aLine [[maybe_unused]], int aImportance [[maybe_unused]] ) override {}
    void DisplayRatline( const SHAPE_LINE_CHAIN& aRatline [[maybe_unused]],
                         PNS::NET_HANDLE         aNet [[maybe_unused]] ) override
    {
    }
    void AddItem( PNS::ITEM* aItem ) override;
    void UpdateItem( PNS::ITEM* aItem ) override;
    void RemoveItem( PNS::ITEM* aItem ) override;
    void Commit() override {}
    bool ImportSizes( PNS::SIZES_SETTINGS& aSizes, PNS::ITEM* aStartItem, PNS::NET_HANDLE aNet,
                      VECTOR2D aStartPosition ) override;

    /**
     * The sizes of the route in progress, asked for again because a size was changed: the rules are asked for the
     * net being routed, on the layer it is on now. @a aStartItem is null once a segment has been fixed, and the rules
     * are then asked at @a aPosition, the head of the route.
     *
     * @return false, leaving @a aSizes alone, when nothing is being routed.
     */
    bool ImportRouteSizes( PNS::ROUTER& aRouter, PNS::SIZES_SETTINGS& aSizes, PNS::ITEM* aStartItem,
                           const VECTOR2I& aPosition );

    /**
     * The clearance the rules ask between the two vias of a differential pair, of the sizes in @a aSizes, on
     * @a aPNSLayer at @a aPosition: the pair's own vias are not checked against each other while routing, so their gap
     * is the only place a clearance rule reaches them. 0 when no rule answers.
     */
    int DiffPairViaClearance( const PNS::SIZES_SETTINGS& aSizes, int aPNSLayer, PNS::NET_HANDLE aNetP,
                              PNS::NET_HANDLE aNetN, const VECTOR2I& aPosition ) const;

    int StackupHeight( int aFirstLayer, int aSecondLayer ) const override;

    int             GetNetCode( PNS::NET_HANDLE aNet [[maybe_unused]] ) const override { return -1; }
    wxString        GetNetName( PNS::NET_HANDLE aNet [[maybe_unused]] ) const override { return wxEmptyString; }
    void            UpdateNet( PNS::NET_HANDLE aNet [[maybe_unused]] ) override {}
    PNS::NET_HANDLE GetOrphanedNetHandle() override;

    void SetDebugDecorator( PNS::DEBUG_DECORATOR* aDec );

    long long int CalculateRoutedPathLength( const PNS::ITEM_SET& aLine, const PNS::SOLID* aStartPad,
                                             const PNS::SOLID* aEndPad, const NETCLASS* aNetClass ) override;
    int64_t       CalculateRoutedPathDelay( const PNS::ITEM_SET& aLine, const PNS::SOLID* aStartPad,
                                            const PNS::SOLID* aEndPad, const NETCLASS* aNetClass ) override;
    int64_t CalculateLengthForDelay( int64_t aDesiredDelay, int aWidth, bool aIsDiffPairCoupled,
                                     int aDiffPairCouplingGap, int aPNSLayer, const NETCLASS* aNetClass ) override;
    int64_t CalculateDelayForShapeLineChain( const SHAPE_LINE_CHAIN& aShape, int aWidth, bool aIsDiffPairCoupled,
                                             int aDiffPairCouplingGap, int aPNSLayer,
                                             const NETCLASS* aNetClass ) override;

    PCB_LAYER_ID GetBoardLayerFromPNSLayer( int aLayer ) const override;
    int          GetPNSLayerFromBoardLayer( PCB_LAYER_ID aLayer ) const override;
    bool         GetSignalAggregate( PNS::NET_HANDLE aNetP, PNS::NET_HANDLE aNetN, long long& aExtraLength,
                                     long long& aExtraDelay ) const override;
    long long    GetNetBoardLength( PNS::NET_HANDLE aNet ) const override;
    void         RemoveBoardConnected( const std::vector<const PNS::ITEM*>& aJoined,
                                       std::set<PNS::ITEM*>&                aItems ) const override;
    bool         TouchesCopperZone( const PNS::ITEM* aItem ) const override;

    void SetStartLayerFromPCBNew( PCB_LAYER_ID aLayer );
    void SetStartLayerFromPNS( int aLayer ) { m_startLayer = aLayer; }

    PNS_LAYER_RANGE SetLayersFromPCBNew( PCB_LAYER_ID aStartLayer, PCB_LAYER_ID aEndLayer );

    virtual PNS::NODE* GetWorld() const override { return m_world; };

    BOARD* GetBoard() const { return m_board; }

    virtual EDA_UNITS GetUnits() const { return EDA_UNITS::MM; };

    PNS::RULE_RESOLVER*   GetRuleResolver() override;
    PNS::DEBUG_DECORATOR* GetDebugDecorator() override;

    std::vector<LENGTH_DELAY_CALCULATION_ITEM> GetLengthDelayCalculationItems( const PNS::ITEM_SET& aLine,
                                                                               const NETCLASS*      aNetClass ) const;

protected:
    PNS_PCBNEW_RULE_RESOLVER* m_ruleResolver;
    PNS::DEBUG_DECORATOR*     m_debugDecorator;

    std::vector<std::unique_ptr<PNS::SOLID>> syncPad( PAD* aPad );
    std::unique_ptr<PNS::SEGMENT>            syncTrack( PCB_TRACK* aTrack );
    std::unique_ptr<PNS::ARC>                syncArc( PCB_ARC* aArc );
    std::unique_ptr<PNS::VIA>                syncVia( PCB_VIA* aVia );
    bool                                     syncTextItem( PNS::NODE* aWorld, BOARD_ITEM* aItem, PCB_LAYER_ID aLayer );
    bool                                     syncDimension( PNS::NODE* aWorld, PCB_DIMENSION_BASE* aDimension );
    bool                                     syncGraphicalItem( PNS::NODE* aWorld, PCB_SHAPE* aItem );
    bool                                     syncZone( PNS::NODE* aWorld, ZONE* aZone, SHAPE_POLY_SET* aBoardOutline );
    bool                                     syncBarcode( PNS::NODE* aWorld, PCB_BARCODE* aBarcode );

    /// Give @a aWorld a new rule resolver and the worst clearance @a aWorstClearance (before the resolver's epsilon).
    void setRules( PNS::NODE* aWorld, int aWorstClearance );
    bool inheritTrackWidthAndDpGap( PNS::ITEM* aItem, const VECTOR2I& aStartPosition, int* aInheritedWidth,
                                    int* aInheritedGap );
    std::vector<LENGTH_DELAY_CALCULATION_ITEM> getLengthDelayCalculationItems( const PNS::ITEM_SET& aLine,
                                                                               const NETCLASS*      aNetClass ) const;

protected:
    PNS::NODE* m_world;
    BOARD*     m_board;
    int        m_startLayer; // The layer the sizes are asked for, in PNS layer coordinates
};

/**
 * Whether the router draws an item's clearance outline (R7, #516): as the display option says, except that the route in
 * hand (its tracks and vias, not items being dragged) follows Ctrl+W's choice once one is made.
 *
 * @param aOption the display option, a TRACK_CLEARANCE_MODE.
 * @param aRouteChoice Ctrl+W's choice for the session, unset until the key is first pressed.
 * @param aIsEdit the item is being dragged, not routed.
 */
bool ShowsClearance( int aOption, std::optional<bool> aRouteChoice, bool aIsTrack, bool aIsVia, bool aIsEdit );

/**
 * Ctrl+W's choice after a press: the route in hand's outline the other way from how it shows now. A press that lands
 * back on what the option shows for a track clears the choice instead, so that the option decides again, for vias too.
 */
std::optional<bool> NextRouteClearanceChoice( int aOption, std::optional<bool> aRouteChoice );


class PNS_KICAD_IFACE : public PNS_KICAD_IFACE_BASE
{
public:
    PNS_KICAD_IFACE();
    ~PNS_KICAD_IFACE() override;

    virtual void SetHostTool( PCB_TOOL_BASE* aTool );

    void SetView( KIGFX::VIEW* aView );
    void EraseView() override;
    bool IsAnyLayerVisible( const PNS_LAYER_RANGE& aLayer ) const override;
    bool IsItemVisible( const PNS::ITEM* aItem ) const override;
    void HideItem( PNS::ITEM* aItem ) override;
    void DisplayItem( const PNS::ITEM* aItem, int aClearance, bool aEdit = false, int aFlags = 0 ) override;
    void DisplayPathLine( const SHAPE_LINE_CHAIN& aLine, int aImportance ) override;
    void DisplayRatline( const SHAPE_LINE_CHAIN& aRatline, PNS::NET_HANDLE aNet ) override;
    void Commit() override;
    void AddItem( PNS::ITEM* aItem ) override;
    void UpdateItem( PNS::ITEM* aItem ) override;
    void RemoveItem( PNS::ITEM* aItem ) override;

    int      GetNetCode( PNS::NET_HANDLE aNet ) const override;
    wxString GetNetName( PNS::NET_HANDLE aNet ) const override;
    void     UpdateNet( PNS::NET_HANDLE aNet ) override;
    bool     GetSignalAggregate( PNS::NET_HANDLE aNetP, PNS::NET_HANDLE aNetN, long long& aExtraLength,
                                 long long& aExtraDelay ) const override;

    EDA_UNITS GetUnits() const override;

    void SetCommitFlags( int aCommitFlags ) { m_commitFlags = aCommitFlags; }

    /// Pads that move on their own. A moved pad otherwise carries its footprint.
    void SetIndependentPads( const std::set<PAD*>& aPads ) { m_independentPads = aPads; }

    /**
     * Footprints that were turned before the router took them, each with a copy of how it was beforehand, which
     * the undo step keeps in place of how the router found it. Consumed by Commit().
     */
    void SetFootprintUndoImages( std::map<FOOTPRINT*, std::unique_ptr<FOOTPRINT>> aImages );

    /**
     * A net's length and delay as DRC will measure them once the route in hand is committed (#519): \a aBoardItems,
     * the net as it is on the board, less what \a aNode has removed from it, with what the node has added and the
     * traces being laid. The route's copper is made into board items for the measure, as the commit would make it,
     * so that it is measured exactly as DRC will measure it.
     */
    LENGTH_DELAY_STATS MeasureNetWithRoute( const std::vector<BOARD_CONNECTED_ITEM*>& aBoardItems, PNS::NODE* aNode,
                                            const PNS::ITEM_SET& aTraces, PNS::NET_HANDLE aNet );

protected:
    /// Make the board item for a router item and note what the commit needs of it (the group it belongs in)
    BOARD_CONNECTED_ITEM* createBoardItem( PNS::ITEM* aItem );

    /// Make the board item for a router's segment, arc or via, and nothing else: the caller owns it (#519)
    BOARD_CONNECTED_ITEM* makeBoardItem( PNS::ITEM* aItem ) const;
    void                  modifyBoardItem( PNS::ITEM* aItem, BOARD_COMMIT& aCommit );

    void clearPreviewItems();

    /**
     * Add a preview item to the view and take ownership of it.
     */
    void addPreviewItem( ROUTER_PREVIEW_ITEM* aItem );

    struct OFFSET
    {
        VECTOR2I p_old, p_new;
    };

    std::map<PAD*, OFFSET>                           m_fpOffsets;
    std::set<PAD*>                                   m_independentPads;
    std::map<FOOTPRINT*, std::unique_ptr<FOOTPRINT>> m_footprintUndoImages;
    KIGFX::VIEW*                                     m_view;

    /** Each preview item is in the view directly so it draws at its own layer's place */
    std::vector<ROUTER_PREVIEW_ITEM*> m_previewItems;

    std::unordered_set<BOARD_ITEM*> m_hiddenItems;

    std::unordered_map<BOARD_ITEM*, EDA_GROUP*>               m_itemGroups;
    std::unordered_set<BOARD_ITEM*>                           m_removedItems;
    std::unordered_map<BOARD_ITEM*, std::vector<BOARD_ITEM*>> m_replacementMap;

    PCB_TOOL_BASE*                m_tool;
    std::unique_ptr<BOARD_COMMIT> m_commit;
    int                           m_commitFlags;
};


#endif
