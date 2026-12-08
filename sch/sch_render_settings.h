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

#ifndef SCH_RENDER_SETTINGS_H
#define SCH_RENDER_SETTINGS_H

#include <gal/color4d.h>
#include <render_settings.h>
#include <transform.h>
#include <unordered_set>
#include <kiid.h>


using KIGFX::COLOR4D;


class SCH_RENDER_SETTINGS : public KIGFX::RENDER_SETTINGS
{
public:
    /// The share of its color an item keeps when a selection memory recall masks it
    static constexpr double DEFAULT_ITEM_MASK_KEEP = 0.15;

    SCH_RENDER_SETTINGS();

    void LoadColors( const COLOR_SETTINGS* aSettings ) override;

    virtual COLOR4D GetColor( const KIGFX::VIEW_ITEM* aItem [[maybe_unused]], int aLayer ) const override
    {
        auto it = m_layerColors.find( aLayer );
        return it == m_layerColors.end() ? COLOR4D::WHITE : it->second;
    }

    bool IsBackgroundDark() const override
    {
        auto it = m_layerColors.find( LAYER_SCHEMATIC_BACKGROUND );
        return it != m_layerColors.end() && it->second.GetBrightness() < 0.5;
    }

    const KIGFX::COLOR4D& GetBackgroundColor() const override
    {
        auto it = m_layerColors.find( LAYER_SCHEMATIC_BACKGROUND );
        return it == m_layerColors.end() ? COLOR4D::BLACK : it->second;
    }

    void SetBackgroundColor( const COLOR4D& aColor ) override
    {
        m_layerColors[ LAYER_SCHEMATIC_BACKGROUND ] = aColor;
    }

    float GetDanglingIndicatorThickness() const
    {
        return (float) m_defaultPenWidth / 3.0F;
    }

    const COLOR4D& GetGridColor() override { return m_layerColors[ LAYER_SCHEMATIC_GRID ]; }
    const COLOR4D& GetCursorColor() override { return m_layerColors[ LAYER_SCHEMATIC_CURSOR ]; }

    bool GetShowPageLimits() const override;

    VECTOR2I TransformCoordinate( const VECTOR2I& aPoint ) const
    {
        return m_Transform.TransformCoordinate( aPoint );
    }

public:
    bool   m_IsSymbolEditor;

    int    m_ShowUnit;               // Show all units if 0
    int    m_ShowBodyStyle;          // Show all body styles if 0

    bool   m_ShowPinsElectricalType;
    bool   m_ShowHiddenPins;
    bool   m_ShowHiddenFields;
    bool   m_ShowVisibleFields;
    bool   m_ShowPinNumbers;         // Force showing of pin numbers (normally symbol-specific)
    bool   m_ShowPinNames;           // Force showing of pin names (normally symbol-specific)
    bool   m_ShowPinAltIcons;
    bool   m_ShowRemappedPinNumbers; // Append the original pin number when a pin is remapped to a pad
    bool   m_ShowDNPMarkers;
    bool   m_ShowDisabled;
    bool   m_ShowGraphicsDisabled;
    bool   m_ShowConnectionPoints;

    /// Selection memory Mask: while true, everything not in m_MaskedItems is drawn dimmed.
    bool                     m_IsItemMaskActive = false;
    std::unordered_set<KIID> m_MaskedItems;

    /// The share of its color an item masked out keeps; the rest is mixed into the sheet's color
    double m_ItemMaskKeep = DEFAULT_ITEM_MASK_KEEP;

    bool   m_OverrideItemColors;

    double m_LabelSizeRatio;         // Proportion of font size to label box
    double m_TextOffsetRatio;        // Proportion of font size to offset text above/below
                                     // wires, buses, etc.
    int    m_PinSymbolSize;
    int    m_SymbolLineWidth;        ///< Override line widths for symbol drawing objects set to default line width.

    TRANSFORM m_Transform;
};


#endif /* SCH_RENDER_SETTINGS_H */
