/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#ifndef DRC_CHECK_BOARD_H
#define DRC_CHECK_BOARD_H

#include <array>
#include <map>
#include <memory>
#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/filename.h>
#include <wx/string.h>

#include <kiid.h>

class BOARD;
class BOARD_CONNECTED_ITEM;
class BOARD_ITEM;
class DRC_ENGINE;
class FOOTPRINT;
class NETINFO_ITEM;
class DRC_CHECK_PROJECT;
struct DRC_CHECK_BOARD_SETTINGS_DATA;


/**
 * One net of the board, as the check board takes it: by name, with the code it has on the board, so that the copy
 * keeps the same codes while it can.
 */
struct DRC_CHECK_BOARD_NET
{
    wxString            m_name;
    int                 m_code = 0;
    wxString            m_chain;
    std::array<KIID, 2> m_terminalPads = { niluuid, niluuid };
    bool                m_isCurrent = true;
};


/**
 * Everything a check reads from a board and its project other than the items: the design settings with the stackup,
 * the net classes, the component class assignments, the tuning profiles, the text variables of the board and of the
 * project, the layers, the variants, the embedded files, the nets and the rules file.
 *
 * It is made from the board on the thread that owns the board (Capture()) and then holds no pointer into that board
 * or its project, so it can be handed to the thread that owns a check board.
 */
class DRC_CHECK_BOARD_SETTINGS
{
public:
    ~DRC_CHECK_BOARD_SETTINGS();

    DRC_CHECK_BOARD_SETTINGS( const DRC_CHECK_BOARD_SETTINGS& ) = delete;
    DRC_CHECK_BOARD_SETTINGS& operator=( const DRC_CHECK_BOARD_SETTINGS& ) = delete;

    /**
     * Copy the settings of @a aBoard.  The net settings are written to their JSON form first, as copying them always
     * does, so the board is not const.
     *
     * @param aRulesPath is the custom rules file the check board's engine reads, or empty for none
     */
    static std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> Capture( BOARD& aBoard, const wxFileName& aRulesPath );

private:
    DRC_CHECK_BOARD_SETTINGS();

    friend class DRC_CHECK_BOARD;

    std::unique_ptr<DRC_CHECK_BOARD_SETTINGS_DATA> m_data;
};


/**
 * A commit, as the check board takes it: a copy of each top-level item it added or changed (a footprint whole when one
 * of its pads changed), and the id of each top-level item it removed.
 *
 * The copies hold no pointer into the board they came from: their nets are recorded by name, their group by id, a
 * group's members by id and a footprint's static component class by its class names, and the copies point at none of
 * them until the check board applies the change.
 */
class DRC_CHECK_BOARD_CHANGES
{
public:
    ~DRC_CHECK_BOARD_CHANGES();

    DRC_CHECK_BOARD_CHANGES( const DRC_CHECK_BOARD_CHANGES& ) = delete;
    DRC_CHECK_BOARD_CHANGES& operator=( const DRC_CHECK_BOARD_CHANGES& ) = delete;

    /**
     * Copy a commit's changes from @a aBoard, given as a board listener hears them
     * (BOARD_LISTENER::OnBoardCompositeUpdate()).  A changed or added item that is not on the board itself stands for
     * the top-level item that holds it; a net added or changed is taken with the items.
     *
     * What a listener hears is not the whole commit: the teardrops BOARD_COMMIT::Push() updates after the commit's
     * own items are left out, so a caller that hands over only what it heard leaves the copy without them.
     */
    static std::unique_ptr<DRC_CHECK_BOARD_CHANGES> Capture( const BOARD&                    aBoard,
                                                             const std::vector<BOARD_ITEM*>& aAdded,
                                                             const std::vector<BOARD_ITEM*>& aRemoved,
                                                             const std::vector<BOARD_ITEM*>& aChanged );

    /// Every top-level item of @a aBoard, as building a check board takes them
    static std::unique_ptr<DRC_CHECK_BOARD_CHANGES> CaptureAll( const BOARD& aBoard );

    size_t ItemCount() const { return m_items.size(); }
    size_t RemovedCount() const { return m_removed.size(); }

private:
    DRC_CHECK_BOARD_CHANGES();

    friend class DRC_CHECK_BOARD;

    /// One copied item and what it points at in the board it came from
    struct ITEM
    {
        std::unique_ptr<BOARD_ITEM> m_copy;
        size_t                      m_index = 0;       ///< its position in the board's list of its kind
        KIID                        m_group = niluuid; ///< the group holding the item, or nil
        std::vector<KIID>           m_members;         ///< the members of a group or generator
        std::vector<std::pair<BOARD_CONNECTED_ITEM*, wxString>>   m_nets; ///< the copy and its descendants, by net name
        std::vector<std::pair<FOOTPRINT*, std::vector<wxString>>> m_componentClasses; ///< static class names
    };

    void addItem( const BOARD_ITEM* aItem );
    void addNet( const NETINFO_ITEM& aNet );

    std::vector<ITEM>                m_items;
    std::vector<KIID>                m_removed;
    std::vector<DRC_CHECK_BOARD_NET> m_nets; ///< nets the copies use, and nets added or changed
    std::vector<wxString>            m_removedNets;
    std::map<wxString, size_t>       m_netIndex; ///< position of each name in m_nets
};


/**
 * A private copy of a board for design rule checks: the check board.
 *
 * It is built from what a check reads (DRC_CHECK_BOARD_SETTINGS) and the board's items (DRC_CHECK_BOARD_CHANGES),
 * and then kept equal to the board by applying each commit's changes and each change of settings.  Items are matched
 * to the board's by KIID, so a check's results name items that the board has.  The check board has its own project,
 * holding copies of the project's settings, its own design rule engine, and its own connectivity, and it keeps its
 * own DRC trees across changes (BOARD::DRC_TREES_EDIT), as the board does across commits.
 *
 * Nothing here reads the board it came from: only Capture() does, on the thread that owns that board, and what it
 * captures can then be applied on another thread.
 */
class DRC_CHECK_BOARD
{
public:
    /// Build the copy from @a aSettings and every item (DRC_CHECK_BOARD_CHANGES::CaptureAll())
    DRC_CHECK_BOARD( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings,
                     std::unique_ptr<DRC_CHECK_BOARD_CHANGES>  aItems );

    ~DRC_CHECK_BOARD();

    DRC_CHECK_BOARD( const DRC_CHECK_BOARD& ) = delete;
    DRC_CHECK_BOARD& operator=( const DRC_CHECK_BOARD& ) = delete;

    /// Capture @a aBoard whole and build its copy: the settings, then every item
    static std::unique_ptr<DRC_CHECK_BOARD> Build( BOARD& aBoard, const wxFileName& aRulesPath );

    /**
     * Apply a commit: removed items leave, changed items are replaced by their new copies, added items join, each
     * at the place the board has it in its list, inside a DRC_TREES_EDIT so that the DRC trees are brought up to
     * date rather than dropped.  What leaves is freed when the edit has ended.  Then the connectivity is brought up
     * to date, as a commit does.
     */
    void Apply( std::unique_ptr<DRC_CHECK_BOARD_CHANGES> aChanges );

    /// Apply a change of settings: everything but the items is copied again, and the engine reads its rules again
    void Apply( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings );

    BOARD*      GetBoard() const { return m_board.get(); }
    DRC_ENGINE& GetEngine() const { return *m_engine; }

    /// Counts each change set and settings set applied, from 0 when built
    int GetGeneration() const { return m_generation; }

private:
    void applySettings( DRC_CHECK_BOARD_SETTINGS_DATA& aData );
    void applyNets( const std::vector<DRC_CHECK_BOARD_NET>& aNets );
    void removeNets( const std::vector<wxString>& aNames );
    void resolveItem( DRC_CHECK_BOARD_CHANGES::ITEM& aItem );
    void linkGroups( const std::vector<DRC_CHECK_BOARD_CHANGES::ITEM>& aItems,
                     const std::vector<BOARD_ITEM*>&                   aOnBoard );

    std::unique_ptr<DRC_CHECK_PROJECT> m_project; ///< declared first: the board's settings point into it
    std::unique_ptr<BOARD>             m_board;
    std::shared_ptr<DRC_ENGINE>        m_engine;
    wxFileName                         m_rulesPath;
    int                                m_generation = 0;
};

#endif // DRC_CHECK_BOARD_H
