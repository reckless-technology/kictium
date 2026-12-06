/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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

#ifndef PCB_PAINTER_H
#define PCB_PAINTER_H

#include <frame_type.h>
#include <gal/definitions.h>
#include <gal/painter.h>
#include <kiid.h>
#include <padstack.h>   // PAD_DRILL_SHAPE
#include <pcb_display_options.h>
#include <math/vector2d.h>
#include <bitset>
#include <memory>
#include <set>
#include <unordered_set>
#include <geometry/shape_segment.h>


class EDA_ITEM;
class PCB_DISPLAY_OPTIONS;
class PCBNEW_SETTINGS;
class PCB_VIEWERS_SETTINGS_BASE;
class BOARD_ITEM;
class PCB_ARC;
class BOARD;
class PCB_VIA;
class PCB_TRACK;
class PAD;
class PCB_SHAPE;
class PCB_GROUP;
class FOOTPRINT;
class ZONE;
class PCB_REFERENCE_IMAGE;
class PCB_TEXT;
class PCB_FIELD;
class PCB_TEXTBOX;
class PCB_DRILL_CHART;
class PCB_DRILL_MAP;
class PCB_TABLE;
class PCB_DIMENSION_BASE;
class PCB_BARCODE;
class PCB_TARGET;
class PCB_POINT;
class PCB_MARKER;
class NET_SETTINGS;
class NETINFO_LIST;
class TEXT_ATTRIBUTES;
class PCB_BOARD_OUTLINE;
class PCB_GRID_ITEM;
struct DRILL_SYMBOL_ENTRY;

/**
 * @return the Pcbnew settings the painter reads its display options from, or nullptr without them.
 */
PCBNEW_SETTINGS* pcbconfig();


namespace KIFONT
{
class FONT;
class METRICS;
}

namespace KIGFX
{
class GAL;

/**
 * PCB specific render settings.
 */
class PCB_RENDER_SETTINGS : public RENDER_SETTINGS
{
public:
    friend class PCB_PAINTER;

    PCB_RENDER_SETTINGS();

    /**
     * Load settings related to display options (high-contrast mode, full or outline modes
     * for vias/pads/tracks and so on).
     *
     * @param aOptions are settings that you want to use for displaying items.
     */
    void LoadDisplayOptions( const PCB_DISPLAY_OPTIONS& aOptions );

    void LoadColors( const COLOR_SETTINGS* aSettings ) override;

    /**
     * Set the high-contrast dimming factor (0 dims nothing, 1 dims the inactive layers out) and recompute the colors
     * that follow it. Net highlight keeps a fixed share of the brightness instead.
     */
    void SetHighContrastDimming( double aDimmingFactor );

    /// The opacity of an item that a mask dims
    static constexpr double ITEM_MASK_OPACITY = 0.2;

    /**
     * Dim everything but these items, as a selection memory recall with Mask does. An empty set masks everything.
     */
    void SetItemMask( std::unordered_set<KIID> aMaskedItems, double aKeepFraction = ITEM_MASK_OPACITY )
    {
        m_maskedItems = std::move( aMaskedItems );
        m_itemMaskKeep = aKeepFraction;
        m_isItemMaskActive = true;
    }

    /// Stop dimming. @return true if a mask was in effect.
    bool ClearItemMask()
    {
        const bool wasActive = m_isItemMaskActive;
        m_isItemMaskActive = false;
        m_maskedItems.clear();
        return wasActive;
    }

    /**
     * Draw the objects that take part in a DRC violation filled in the DRC color, and leave the markers' own glyphs
     * undrawn for them (design section 5.3). The color alone is not the signal: DRC_VIOLATION_OVERLAY adds the pattern.
     */
    void SetDrcViolators( std::unordered_set<KIID> aViolators, std::unordered_set<KIID> aShownIds )
    {
        m_drcViolators = std::move( aViolators );
        m_drcShownIds = std::move( aShownIds );
    }

    /// The objects drawn in the DRC color, as SetDrcViolators() was last given them
    const std::unordered_set<KIID>& GetDrcViolators() const { return m_drcViolators; }

    /// True when a marker naming \a aItemId has its objects drawn in the overlay, so it draws no glyph of its own
    bool IsDrcShown( const KIID& aItemId ) const { return m_isDrcOverlayEnabled && m_drcShownIds.contains( aItemId ); }

    bool IsDrcViolator( const KIID& aItemId ) const
    {
        return m_isDrcOverlayEnabled && m_drcViolators.contains( aItemId );
    }

    /// Turn the overlay off to get KiCad's marker glyphs and the objects' own colors back
    void SetDrcOverlayEnabled( bool aIsEnabled ) { m_isDrcOverlayEnabled = aIsEnabled; }
    bool IsDrcOverlayEnabled() const { return m_isDrcOverlayEnabled; }

    /// The color of the violating objects: the DRC error color, opaque
    COLOR4D GetDrcViolationColor() const;

    /// @copydoc RENDER_SETTINGS::GetColor()
    COLOR4D GetColor( const VIEW_ITEM* aItem, int aLayer ) const override;

    /// Board-specific version
    COLOR4D GetColor( const BOARD_ITEM* aItem, int aLayer ) const;

    /// nullptr version
    COLOR4D GetColor( std::nullptr_t, int aLayer ) const
    {
        return GetColor( static_cast<const BOARD_ITEM*>( nullptr ), aLayer );
    }

    /**
     * Let the canvas fade these VIEW layers as a whole for high contrast, see GAL::SetSceneLayerDim().
     * Only layers whose dim does not depend on the item qualify.
     */
    void SetCanvasFadedLayers( const std::bitset<MAX_LAYERS_FOR_VIEW>& aLayers ) { m_canvasFadedLayers = aLayers; }

    bool IsCanvasFadedLayer( int aLayer ) const;

    /**
     * Whether the color theme names a Multi-Layer color (#199). Then a through-hole pad and a through via are drawn in
     * that color on every copper layer, and a pad's hole in the theme's pad hole color. A theme that does not name
     * one draws them as KiCad does.
     */
    bool HasMultiLayerColor() const;

    /**
     * Whether high contrast leaves \a aItem undimmed and shown for being a through-hole pad or a through via, which
     * stays fully visible in the dimmed and hidden single-layer modes, as in Altium (5.7).
     */
    bool IsThroughHoleKept( const BOARD_ITEM* aItem ) const;

    bool HasCanvasFadedLayers() const { return m_canvasFadedLayers.any(); }

    /**
     * @copydoc RENDER_SETTINGS::GetLayerDim()
     */
    bool GetLayerDim( int aLayer, COLOR4D& aToward, double& aKeep ) const override;

    /**
     * @copydoc RENDER_SETTINGS::IsDimExempt()
     */
    bool IsDimExempt( const VIEW_ITEM* aItem ) const override;

    bool GetShowPageLimits() const override;

    inline bool IsBackgroundDark() const override
    {
        auto it = m_layerColors.find( LAYER_PCB_BACKGROUND );

        if( it == m_layerColors.end() )
            return false;

        return it->second.GetBrightness() < 0.5;
    }

    const COLOR4D& GetBackgroundColor() const override
    {
        auto it = m_layerColors.find( LAYER_PCB_BACKGROUND );
        return it == m_layerColors.end() ? COLOR4D::BLACK : it->second;
    }

    void SetBackgroundColor( const COLOR4D& aColor ) override
    {
        m_layerColors[ LAYER_PCB_BACKGROUND ] = aColor;
    }

    const COLOR4D& GetGridColor() override { return m_layerColors[ LAYER_GRID ]; }

    const COLOR4D& GetCursorColor() override { return m_layerColors[ LAYER_CURSOR ]; }

    NET_COLOR_MODE GetNetColorMode() const { return m_netColorMode; }
    void SetNetColorMode( NET_COLOR_MODE aMode ) { m_netColorMode = aMode; }

    /// Whether the color a net has (its own or its netclass's) is what its copper is drawn in: the override is on
    /// for the board and has not been switched off for this net.
    bool IsNetColorOverrideApplied( int aNetCode ) const
    {
        return m_netColorMode == NET_COLOR_MODE::ALL && !m_netsWithoutColorOverride.contains( aNetCode );
    }

    /// Nets whose copper is drawn in the layer's color although the override is on (Display Override > Selected Off)
    std::set<int>&       GetNetsWithoutColorOverride() { return m_netsWithoutColorOverride; }
    const std::set<int>& GetNetsWithoutColorOverride() const { return m_netsWithoutColorOverride; }

    bool IsGroupEditModeActive() const { return m_groupEditModeActive; }
    void SetGroupEditModeActive( bool aActive ) { m_groupEditModeActive = aActive; }

    double GetOutsideGroupOpacity() const { return m_outsideGroupOpacity; }

    std::map<int, KIGFX::COLOR4D>& GetNetColorMap() { return m_netColors; }

    std::set<int>& GetHiddenNets() { return m_hiddenNets; }
    const std::set<int>& GetHiddenNets() const { return m_hiddenNets; }

    // Net chain highlight support (grouped nets).  Empty when no chain highlight active.
    const wxString& GetHighlightedNetChain() const { return m_highlightedNetChain; }
    void SetHighlightedNetChain( const wxString& aNetChain ) { m_highlightedNetChain = aNetChain; }

    // Items referenced by geometric constraint shadow layer draws only for these
    // refreshed each board-wide diagnosis
    const std::unordered_set<KIID>& GetConstrainedItems() const { return m_constrainedItems; }
    void SetConstrainedItems( std::unordered_set<KIID> aItems ) { m_constrainedItems = std::move( aItems ); }

    // Members of badge-selected constraint shadows drawn brighter and thicker
    const std::unordered_set<KIID>& GetHighlightedConstraintMembers() const
    {
        return m_highlightedConstraintMembers;
    }

    void SetHighlightedConstraintMembers( std::unordered_set<KIID> aItems )
    {
        m_highlightedConstraintMembers = std::move( aItems );
    }

public:
    bool               m_ForcePadSketchModeOn;
    bool               m_ForceShowFieldsWhenFPSelected;

    ZONE_DISPLAY_MODE  m_ZoneDisplayMode;
    HIGH_CONTRAST_MODE m_ContrastModeDisplay;

    PAD*               m_PadEditModePad;       // Pad currently in Pad Edit Mode (if any)

    /// The share of its brightness an item a net highlight does not highlight keeps
    static constexpr float HIGHLIGHT_KEPT_BRIGHTNESS = 0.6f;

    /**
     * Altium's live net highlighting (#222): the net under the cursor stays as it is and everything else dims to
     * HIGHLIGHT_KEPT_BRIGHTNESS, by \a aLevel (0 dims nothing, 1 dims fully) while the highlight ramps. It is separate
     * from the highlight a Ctrl+click holds, and the two can be on together.
     *
     * @param aNetCode is the net, or -1 for none.
     */
    void SetLiveHighlight( int aNetCode, double aLevel )
    {
        m_liveHighlightNetCode = aNetCode;
        m_liveHighlightLevel = aLevel;
    }

    int    GetLiveHighlightNetCode() const { return m_liveHighlightNetCode; }
    double GetLiveHighlightLevel() const { return m_liveHighlightLevel; }

    /// The share of its brightness an item the live highlight does not highlight keeps at the live level
    double GetLiveKeptBrightness() const;

protected:
    /// Set the high-contrast factor and what follows it, without recomputing the colors
    void applyHighContrastDimming( double aDimmingFactor );

    /// Maximum font size for netnames (and other dynamically shown strings)
    static const double MAX_FONT_SIZE;

    /// How to display nets and netclasses with color overrides
    NET_COLOR_MODE     m_netColorMode;

    /// Overrides for specific netclass colors
    std::map<wxString, KIGFX::COLOR4D> m_netclassColors;

    /// Overrides for specific net colors, stored as netcodes for the ratsnest to access easily
    std::map<int, KIGFX::COLOR4D> m_netColors;

    /// Net codes for which the net color override is switched off
    std::set<int> m_netsWithoutColorOverride;

    /// Set of net codes that should not have their ratsnest displayed
    std::set<int> m_hiddenNets;

    // These opacity overrides multiply with any opacity in the base layer color
    double m_trackOpacity;           ///< Opacity override for all tracks
    double m_viaOpacity;             ///< Opacity override for all types of via
    double m_padOpacity;             ///< Opacity override for SMD pads and PTHs
    double m_zoneOpacity;            ///< Opacity override for filled zones
    double m_imageOpacity;           ///< Opacity override for user images
    double m_filledShapeOpacity;     ///< Opacity override for graphic shapes

    bool   m_groupEditModeActive; ///< True when inside an entered group
    double m_outsideGroupOpacity; ///< Opacity override for items outside the entered group

    bool isInEnteredGroup( const BOARD_ITEM* aItem ) const;

    wxString m_highlightedNetChain;  ///< Active highlighted chain name (if any)

    /// Gates the constraint-shadow draw
    std::unordered_set<KIID> m_constrainedItems;

    /// Selected constraint members shadow highlighted
    std::unordered_set<KIID> m_highlightedConstraintMembers;

    /// True while a selection memory recall masks everything but the items in m_maskedItems
    bool m_isItemMaskActive = false;

    /// The share of its opacity an item keeps while the mask dims it
    double m_itemMaskKeep = ITEM_MASK_OPACITY;
    int    m_liveHighlightNetCode = -1;
    double m_liveHighlightLevel = 0.0;

    std::unordered_set<KIID> m_maskedItems;

    /// True when violating objects are recolored; the objects are in m_drcViolators
    bool                     m_isDrcOverlayEnabled = true;
    std::unordered_set<KIID> m_drcViolators;
    std::unordered_set<KIID> m_drcShownIds;

    /** Layers the canvas fades for high contrast, see SetCanvasFadedLayers() */
    std::bitset<MAX_LAYERS_FOR_VIEW> m_canvasFadedLayers;
};


/**
 * Contains methods for drawing PCB-specific items.
 */
class PCB_PAINTER : public PAINTER
{
public:
    PCB_PAINTER( GAL* aGal, FRAME_T aFrameType );

    virtual PCB_RENDER_SETTINGS* GetSettings() override
    {
        return &m_pcbSettings;
    }

    virtual bool Draw( const VIEW_ITEM* aItem, int aLayer ) override;

    virtual bool HasUniformColor( const VIEW_ITEM* aItem, int aLayer ) const override;

    /**
     * True when changing the board's visible layers from \p aBefore to \p aAfter changes what
     * Draw() produces for \p aItem.
     *
     * The view hides and shows whole layers by itself, so this only covers drawing that reads the
     * board's visible layers. Keep it in step with those reads.
     */
    static bool VisibleLayersChangeDrawing( const BOARD_ITEM* aItem, const LSET& aBefore, const LSET& aAfter );

protected:
    PCB_VIEWERS_SETTINGS_BASE* viewer_settings();

    /**
     * True when a zone's only visual is its outline, as for a rule area or outline-only display.
     */
    bool zoneOutlineOnly( const ZONE* aZone ) const;

    // Drawing functions for various types of PCB-specific items
    void draw( const PCB_TRACK* aTrack, int aLayer );
    void draw( const PCB_ARC* aArc, int aLayer );
    void draw( const PCB_VIA* aVia, int aLayer );
    void draw( const PAD* aPad, int aLayer );

    void drawDrillSymbol( const BOARD_ITEM* aItem, int aLayer );

    /**
     * One hole's marks for one map. Shared so that the map can draw them itself while it is
     * being dragged, when the holes' own view bounds still describe where the marks were.
     */
    void drawDrillMarks( const PCB_DRILL_MAP* aMap, const std::vector<DRILL_SYMBOL_ENTRY>& aEntries,
                         const COLOR4D& aColor, const KIFONT::METRICS& aFontMetrics );

    void draw( const PCB_DRILL_MAP* aMap, int aLayer );

    void drawChartSymbols( const PCB_DRILL_CHART* aChart, int aLayer );
    void draw( const PCB_SHAPE* aSegment, int aLayer );
    void draw( const PCB_REFERENCE_IMAGE* aBitmap, int aLayer );
    void draw( const PCB_FIELD* aField, int aLayer );
    void draw( const PCB_TEXT* aText, int aLayer );
    void draw( const PCB_TEXTBOX* aText, int aLayer );
    void draw( const PCB_TABLE* aTable, int aLayer );
    void draw( const FOOTPRINT* aFootprint, int aLayer );
    void draw( const PCB_GROUP* aGroup, int aLayer );
    void draw( const ZONE* aZone, int aLayer );
    void draw( const PCB_BARCODE* aBarcode, int aLayer );
    void draw( const PCB_DIMENSION_BASE* aDimension, int aLayer );
    void draw( const PCB_POINT* aPoint, int aLayer );
    void draw( const PCB_TARGET* aTarget );
    void draw( const PCB_MARKER* aMarker, int aLayer );
    void draw( const PCB_BOARD_OUTLINE* aBoardOutline, int aLayer );
    void draw( const PCB_GRID_ITEM* aGridItem, int aLayer );

    /**
     * Get the thickness to draw for a line (e.g. 0 thickness lines get a minimum value).
     *
     * @param aActualThickness line own thickness
     * @return the thickness to draw
     */
    int getLineThickness( int aActualThickness ) const;

    /**
     * Return drill shape of a pad.
     */
    virtual PAD_DRILL_SHAPE getDrillShape( const PAD* aPad ) const;

    /**
     * Return hole shape for a pad (internal units): a SHAPE_SEGMENT, or a SHAPE_SIMPLE for a
     * rectangular hole.
     */
    virtual std::shared_ptr<SHAPE> getPadHoleShape( const PAD* aPad ) const;

    /**
     * Return drill diameter for a via (internal units).
     */
    virtual int getViaDrillSize( const PCB_VIA* aVia ) const;

    void strokeText( const wxString& aText, const VECTOR2I& aPosition,
                     const TEXT_ATTRIBUTES& aAttrs, const KIFONT::METRICS& aFontMetrics );

    void renderNetNameForSegment( const SHAPE_SEGMENT& aSeg, const COLOR4D& aColor, const wxString& aNetName ) const;

    /**
     * Draw backdrill indicator (two semi-circles) at the given center point.
     *
     * @param aItem the board item (for color lookup)
     * @param aCenter center point of the indicator
     * @param aBackdrillSize diameter of the backdrill
     * @param aMustCutLayer layer the backdrill must cut
     * @param aOffset dash offset (so that top and bottom backdrills at the same radius will alternate colors)
     */
    void drawBackdrillIndicator( const BOARD_ITEM* aItem, const VECTOR2D& aCenter, int aBackdrillSize,
                                 PCB_LAYER_ID aMustCutLayer, int aOffset );

    /**
     * Draw post-machining indicator (dashed circle) at the given center point.
     *
     * @param aItem the board item (for color lookup)
     * @param aCenter center point of the indicator
     * @param aLayer layer to use for color
     */
    void drawPostMachiningIndicator( const BOARD_ITEM* aItem, const VECTOR2D& aCenter, PCB_LAYER_ID aLayer );

protected:
    PCB_RENDER_SETTINGS m_pcbSettings;
    FRAME_T             m_frameType;

    int                 m_maxError;
    int                 m_holePlatingThickness;
    int                 m_lockedShadowMargin;
};


/**
 * Decide which GAL draw pass paints a zone's outline.
 *
 * When the outline is the zone's only visual (rule area, or outline-only display) it is drawn on
 * the zone layer, which sorts above copper, so tracks and pads can't paint over it. A zone shown
 * filled draws its outline on the copper layer, beneath its own fill on the zone layer.
 */
bool ZoneOutlineDrawnOnLayer( bool aOutlineOnly, int aLayer );

} // namespace KIGFX

#endif /* PCB_PAINTER_H */
