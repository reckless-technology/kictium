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

#pragma once

#include <vector>

#include <wx/colour.h>
#include <wx/string.h>

#include <board_stackup_manager/board_stackup.h>
#include <board_stackup_manager/dielectric_material.h>
#include <layer_ids.h>

class BOARD;


/// The kinds of layer the Layer Stack Manager tells apart, which are also its row shading
enum class STACKUP_ROW_KIND
{
    COPPER,
    DIELECTRIC,
    MASK,
    SILK,
    PASTE
};


/// The background and text colors of a row of a kind
struct STACKUP_ROW_COLORS
{
    wxColour m_background;
    wxColour m_text;
};


/**
 * The colors the Layer Stack Manager shades its rows with. They differ in luminance, never in hue alone (the five
 * backgrounds are at least 0.1 apart in relative luminance, and each text color reads on its background at 4.5:1 or
 * better), so the kinds can be told apart without seeing color.
 */
STACKUP_ROW_COLORS StackupRowColors( STACKUP_ROW_KIND aKind );

/// The relative luminance of a color, 0 (black) to 1 (white), as the WCAG defines it
double RelativeLuminance( const wxColour& aColor );


/// One row of the Layer Stack Manager's table: a layer, or one sublayer of a dielectric
struct STACKUP_ROW
{
    BOARD_STACKUP_ITEM* m_item = nullptr;
    int                 m_sublayer = 0;
    STACKUP_ROW_KIND    m_kind = STACKUP_ROW_KIND::COPPER;
    int                 m_number = 0; ///< from 1, from the top of the stack
    wxString            m_name;
    wxString            m_material;
    wxString            m_type;
    double              m_weight = 0.0;  ///< ounces per square foot, copper only
    int                 m_thickness = 0; ///< internal units
    bool                m_hasThickness = false;
    double              m_epsilonR = 0.0;
    bool                m_hasEpsilonR = false;
    double              m_lossTangent = 0.0;
    bool                m_hasLossTangent = false;
};


/// What the stack adds up to
struct STACKUP_TOTALS
{
    int m_copperLayers = 0;
    int m_rows = 0;
    int m_thickness = 0; ///< internal units, as the board's thickness is computed from the stackup
};


/// Whether the stack mirrors about its middle, and where it first does not
struct STACKUP_SYMMETRY
{
    bool     m_symmetric = true;
    int      m_firstRow = 0; ///< the row numbers of the first pair that differs, from 1
    int      m_secondRow = 0;
    wxString m_difference; ///< what differs, translated, empty when symmetric
};


/// Ounces of copper per square foot for a copper thickness: one ounce is 34.7 micrometers
double CopperWeightOunces( int aThickness );

/// The thickness of a copper weight, internal units
int CopperThicknessFromWeight( double aOunces );


/**
 * The Layer Stack Manager's working copy of the board's stackup (#BOARD_STACKUP, the data Board Setup's Physical
 * Stackup page edits), with the copper layer count and everything computed from them.
 *
 * Nothing here touches the board: #CommitStackupToBoard() does, and is the same function Board Setup's page uses.
 */
class STACKUP_MODEL
{
public:
    /**
     * Start from the board's stackup, or the default one for its layers when it has none.
     */
    explicit STACKUP_MODEL( const BOARD& aBoard );

    /// Start from a stackup: for tests
    STACKUP_MODEL( const BOARD_STACKUP& aStackup, int aCopperLayerCount );

    STACKUP_MODEL( const STACKUP_MODEL& aOther ) = default;
    STACKUP_MODEL& operator=( const STACKUP_MODEL& aOther ) = default;

    const BOARD_STACKUP& Stackup() const { return m_stackup; }
    BOARD_STACKUP&       Stackup() { return m_stackup; }

    int CopperLayerCount() const { return m_copperLayerCount; }

    /// Equal when the copper layer counts are and the stackups are
    bool operator==( const STACKUP_MODEL& aOther ) const;
    bool operator!=( const STACKUP_MODEL& aOther ) const { return !operator==( aOther ); }

    /// The rows of the enabled layers, top of the board first, dielectric sublayers one row each
    std::vector<STACKUP_ROW> Rows();

    STACKUP_TOTALS   Totals();
    STACKUP_SYMMETRY Symmetry();

    /// The name column, with a dielectric's sublayer number when it has more than one
    static wxString RowName( const BOARD_STACKUP_ITEM& aItem, int aSublayer );

    /// Add a dielectric sublayer after a dielectric row, as Board Setup's Add Dielectric Layer does, with the values
    /// of the sublayer it follows. False when the row is not a dielectric.
    bool AddDielectricAfter( int aRowNumber );

    /// Remove a dielectric sublayer. Only a dielectric of two or more sublayers can lose one, as in Board Setup.
    bool CanRemoveDielectric( int aRowNumber );
    bool RemoveDielectric( int aRowNumber );

    /// Two more inner copper layers with a dielectric above each, before the bottom copper. False at 32 layers.
    bool CanAddCopperPair() const;
    bool AddCopperPair();

    /// Take the last two inner copper layers, and the dielectric above each, away. False below 4 layers.
    bool CanRemoveCopperPair() const;
    bool RemoveCopperPair();

    /// The inner copper layers a RemoveCopperPair() would remove
    std::vector<PCB_LAYER_ID> LayersOfLastCopperPair() const;

    /**
     * The values Board Setup's page accepts: Epsilon R and the loss tangent not negative, no thickness negative.
     *
     * @param aMessage receives the reasons, one a line, when it returns false.
     */
    bool Validate( wxString* aMessage );

    /// The materials Board Setup offers for a kind of layer, with the ones the stack already uses added
    DIELECTRIC_SUBSTRATE_LIST MaterialList( BOARD_STACKUP_ITEM_TYPE aType );

    /// Give a layer a material from a list: its name, Epsilon R and loss tangent, and the color Board Setup picks
    static void ApplySubstrate( BOARD_STACKUP_ITEM& aItem, int aSublayer, const DIELECTRIC_SUBSTRATE& aSubstrate );

private:
    void renumberDielectrics();

    BOARD_STACKUP m_stackup;
    int           m_copperLayerCount;
};


/// What a staged stackup owes the board it was staged from, when the board may have changed since
enum class STACKUP_STALENESS
{
    CURRENT, ///< the board's stackup and copper layer count are what the staged copy started from
    RELOAD,  ///< the board's differ and nothing was edited: the staged copy can read the board again
    CONFLICT ///< the board's differ and the staged copy has edits of its own: the person decides
};

/**
 * Whether a stackup staged from a board still matches the board.
 *
 * @param aStagedFrom the stackup and copper layer count the staged copy started from.
 * @param aBoardNow the board's stackup and copper layer count now.
 * @param aIsEdited true when the staged copy has edits that were not applied.
 */
STACKUP_STALENESS StackupStaleness( const STACKUP_MODEL& aStagedFrom, const STACKUP_MODEL& aBoardNow, bool aIsEdited );

/**
 * Write a stackup to the board the way Board Setup's Physical Stackup page does: the enabled items replace the
 * board's stackup, the board thickness is taken from it, and the stackup is marked as the board's own.
 *
 * @param aStackup holds the items to write (those enabled) and the stackup-wide flags.
 * @return true when something changed. The caller calls the frame's OnModify() then.
 */
bool CommitStackupToBoard( BOARD* aBoard, const BOARD_STACKUP& aStackup );

/**
 * Make the board have a number of copper layers, as Board Setup's Board Editor Layers page does when the count
 * changes: the inner layers are enabled or disabled, made visible, and through-hole pads get the new ones. Items on
 * layers that go are removed, so the caller asks first (see #BOARD::HasItemsOnLayer).
 *
 * @return true when the count changed.
 */
bool SetBoardCopperLayerCount( BOARD* aBoard, int aCopperLayerCount );
