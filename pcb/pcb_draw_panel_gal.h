/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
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

#ifndef PCB_DRAW_PANEL_GAL_H_
#define PCB_DRAW_PANEL_GAL_H_

#include <class_draw_panel_gal.h>
#include <layer_ids.h>
#include <pcb_view.h>
#include <view/view_item.h>

class DS_PROXY_VIEW_ITEM;
class RATSNEST_VIEW_ITEM;
class CONNECTIVITY_DATA;
class PROGRESS_REPORTER;

/// Apply pcbnew's canonical GAL layer order (copper and zones below silk, fab
/// and courtyard) to any view, including ones that are not a PCB_DRAW_PANEL_GAL.
void ApplyPcbGalLayerOrder( KIGFX::VIEW* aView );

/// Make pcbnew's derived layers (pad copper, zones, holes, netnames) follow their board layer's
/// visibility on any view, and keep the zoom-sized footprint anchor uncached.
void ApplyPcbGalLayerDeps( KIGFX::VIEW* aView );

class PCB_DRAW_PANEL_GAL : public EDA_DRAW_PANEL_GAL
{
public:
    PCB_DRAW_PANEL_GAL( wxWindow* aParentWindow, wxWindowID aWindowId, const wxPoint& aPosition,
                        const wxSize& aSize, KIGFX::GAL_DISPLAY_OPTIONS& aOptions,
                        GAL_TYPE aGalType = GAL_TYPE_MODERN );

    virtual ~PCB_DRAW_PANEL_GAL();

    /**
     * Add all items from the current board to the VIEW, so they can be displayed by GAL.
     *
     * @param aBoard is the PCB to be loaded.
     * @param aReporter is the optional #REPORTER object to write status messages to.
     */
    void DisplayBoard( BOARD* aBoard, PROGRESS_REPORTER* aReporter = nullptr );

    /**
     * Keep an item in the view across #DisplayBoard(), which empties the view: the item is added to it now and
     * again each time a board is displayed. The canvas does not own it, and it must be taken out (a null item) or
     * outlive the canvas.
     */
    void SetPersistentItem( KIGFX::VIEW_ITEM* aItem );

    /// Keep one more item in the view across #DisplayBoard, as #SetPersistentItem does; the caller owns it.
    void AddPersistentItem( KIGFX::VIEW_ITEM* aItem );

    /**
     * Set or update drawing-sheet used by the draw panel.
     *
     * @param aDrawingSheet is the drawing-sheet to be used.  The object is then owned by
     *                      #PCB_DRAW_PANEL_GAL.
     */
    void SetDrawingSheet( DS_PROXY_VIEW_ITEM* aDrawingSheet );

    DS_PROXY_VIEW_ITEM* GetDrawingSheet() const { return m_drawingSheet.get(); }

    // TODO(JE) Look at optimizing this out
    /**
     * Update the color settings in the painter and GAL.
     */
    void UpdateColors();

    /**
     * Push a GRID_SOURCE for every PCB_GRIDITEM on the board to the GAL.
     */
    void prepareGridSources() override;

    /// @copydoc EDA_DRAW_PANEL_GAL::SetHighContrastLayer()
    virtual void SetHighContrastLayer( int aLayer ) override
    {
        SetHighContrastLayer( static_cast< PCB_LAYER_ID >( aLayer ) );
    }

    /// SetHighContrastLayer(), with some extra smarts for PCB.
    void SetHighContrastLayer( PCB_LAYER_ID aLayer );

    /**
     * Follow an active layer change when nothing else that colours items has changed. Layers the
     * canvas fades are left alone, see PCB_RENDER_SETTINGS::GetLayerDim().
     */
    void ChangeHighContrastLayer( PCB_LAYER_ID aLayer );

    /**
     * Hold back the colour pass of an active layer change.
     *
     * The caller must recolour before the next paint, or the old colours stay.
     */
    /// True when a layer change skipped its colour pass and nothing has redone it.
    bool WasRecolorDeferred() const { return m_recolorDeferred; }

    class DEFERRED_RECOLOR
    {
    public:
        DEFERRED_RECOLOR( PCB_DRAW_PANEL_GAL* aPanel ) :
                m_panel( aPanel )
        {
            if( m_panel )
            {
                m_panel->m_suppressRecolor = true;
                m_panel->m_recolorDeferred = false;
            }
        }

        ~DEFERRED_RECOLOR()
        {
            if( m_panel )
                m_panel->m_suppressRecolor = false;
        }

        DEFERRED_RECOLOR( const DEFERRED_RECOLOR& ) = delete;
        DEFERRED_RECOLOR& operator=( const DEFERRED_RECOLOR& ) = delete;

    private:
        PCB_DRAW_PANEL_GAL* m_panel;
    };

    /// @copydoc EDA_DRAW_PANEL_GAL::SetTopLayer()
    virtual void SetTopLayer( int aLayer ) override
    {
        SetTopLayer( static_cast< PCB_LAYER_ID >( aLayer ) );
    }

    /// SetTopLayer(), with some extra smarts for PCB.
    void SetTopLayer( PCB_LAYER_ID aLayer );

    /**
     * Update "visibility" property of each layer of a given #BOARD.
     *
     * @param aBoard contains layers visibility settings to be applied.
     */
    void SyncLayersVisibility( const BOARD* aBoard );

    /**
     * Apply the layer and element visibility of a #BOARD to a view.
     *
     * @param aView is the view to update.
     * @param aBoard contains layers visibility settings to be applied.
     * @param aActiveLayer is the layer being edited. Its clearance outlines are the only ones shown,
     *                     and none are if it is not a copper layer.
     */
    static void SyncLayersVisibility( KIGFX::VIEW& aView, const BOARD* aBoard, PCB_LAYER_ID aActiveLayer );

    /// @copydoc EDA_DRAW_PANEL_GAL::GetMsgPanelInfo()
    void GetMsgPanelInfo( EDA_DRAW_FRAME* aFrame, std::vector<MSG_PANEL_ITEM>& aList ) override;

    /// @copydoc EDA_DRAW_PANEL_GAL::OnShow()
    void OnShow() override;

    bool SwitchBackend( GAL_TYPE aGalType ) override;

    /// Force refresh of the ratsnest visual representation.
    void RedrawRatsnest();

    /// @copydoc EDA_DRAW_PANEL_GAL::GetDefaultViewBBox()
    BOX2I GetDefaultViewBBox() const override;

    virtual KIGFX::PCB_VIEW* GetView() const override;

protected:
    /// Reassign layer order to the initial settings.
    void setDefaultLayerOrder();

    /**
     * Give the layers of the board's stack the draw order of the stack draw order setting, when it is on.
     *
     * @return the copper layer count the order was made for, or 0 when the setting is off or there is no board.
     */
    int applyStackDrawOrder( PCB_LAYER_ID aActiveLayer );

    /// Set rendering targets & dependencies for layers.
    void setDefaultLayerDeps();

    /**
     * Let a retained scene apply the high contrast dim of cached layers whose dim does not depend
     * on the item.
     */
    void updateCanvasFadedLayers();

    /**
     * Make @p aLayer the high contrast layer. @p aOnlyLayerChanged lets faded layers keep their colours.
     */
    void applyHighContrastLayer( PCB_LAYER_ID aLayer, bool aOnlyLayerChanged );

    /**
     * Add the ratsnest items the current canvas needs.
     */
    void addRatsnest( std::shared_ptr<CONNECTIVITY_DATA> aConnectivity );

    void beforeRedraw() override;

protected:
    std::unique_ptr<DS_PROXY_VIEW_ITEM> m_drawingSheet;  ///< Currently used drawing-sheet.

    /** A layer change is holding back its colour pass, see DEFERRED_RECOLOR */
    bool m_suppressRecolor = false;

    /** A colour pass was skipped and still owes the caller a recolour */
    bool m_recolorDeferred = false;

    /** High contrast was on at the last recolour, so the next one may bring items back */
    bool m_highContrastShown = false;

    /** High contrast hid inactive layers at the last recolour, which the canvas cannot fade away */
    bool m_highContrastHidden = false;

    /** The active layer the item colours were last computed for */
    PCB_LAYER_ID m_coloredLayer = UNDEFINED_LAYER;

    /** The copper layer count the stack draw order was last applied for, or 0 when it is not in use */
    int m_stackDrawOrderCopperCount = 0;

    KIGFX::VIEW_ITEM* m_persistentItem = nullptr; ///< see SetPersistentItem()

    std::vector<KIGFX::VIEW_ITEM*> m_extraPersistentItems; ///< see AddPersistentItem()

    std::unique_ptr<RATSNEST_VIEW_ITEM> m_ratsnest;      ///< Ratsnest view item
    std::unique_ptr<RATSNEST_VIEW_ITEM> m_localRatsnest; /**< Moving items' part, when split off */
};

#endif /* PCB_DRAW_PANEL_GAL_H_ */
