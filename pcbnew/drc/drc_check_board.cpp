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

#include <drc/drc_check_board.h>

#include <algorithm>
#include <set>
#include <tuple>
#include <unordered_set>

#include <board.h>
#include <board_design_settings.h>
#include <constraints/pcb_constraint.h>
#include <component_classes/component_class.h>
#include <component_classes/component_class_manager.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_engine.h>
#include <eda_pattern_match.h>
#include <embedded_files.h>
#include <footprint.h>
#include <git/project_git_utils.h>
#include <netinfo.h>
#include <pcb_generator.h>
#include <pcb_group.h>
#include <pcb_plot_params.h>
#include <pcb_point.h>
#include <pcb_track.h>
#include <project.h>
#include <project/component_class_settings.h>
#include <project/net_settings.h>
#include <project/project_file.h>
#include <project/project_local_settings.h>
#include <project/tuning_profiles.h>
#include <title_block.h>
#include <zone.h>


/**
 * The check board's own project: it holds copies of what the board's project gives a check (the net classes, the
 * component class assignments, the tuning profiles, the text variables and the project's name), and is never shared
 * with the board it copies.  It has no settings manager, so nothing in it is ever saved, and it answers for its file
 * and its name itself, which only the settings manager may set on a PROJECT.
 */
class DRC_CHECK_PROJECT : public PROJECT
{
public:
    DRC_CHECK_PROJECT() :
            m_file( std::make_unique<PROJECT_FILE>( wxEmptyString ) ),
            m_localSettings( std::make_unique<PROJECT_LOCAL_SETTINGS>( this, wxEmptyString ) )
    {
    }

    void SetFullName( const wxString& aFullName ) { m_fullName = wxFileName( aFullName ); }

    PROJECT_FILE& GetProjectFile() const override { return *m_file; }

    /// The visible layers and items, which a check of mirrored text reads (BOARD::IsLayerVisible())
    PROJECT_LOCAL_SETTINGS& GetLocalSettings() const override { return *m_localSettings; }

    std::map<wxString, wxString>& GetTextVars() const override { return m_file->m_TextVars; }

    const wxString GetProjectFullName() const override { return m_fullName.GetFullPath(); }
    const wxString GetProjectPath() const override { return m_fullName.GetPathWithSep(); }
    const wxString GetProjectDirectory() const override { return m_fullName.GetPath(); }
    const wxString GetProjectName() const override { return m_fullName.GetName(); }
    bool           IsNullProject() const override { return m_fullName.GetName().IsEmpty(); }

    /// As PROJECT::TextVarResolver(), which reads a project file only the settings manager can give a PROJECT
    bool TextVarResolver( wxString* aToken ) const override
    {
        if( aToken->IsSameAs( wxT( "PROJECTNAME" ) ) )
        {
            *aToken = GetProjectName();
            return true;
        }

        if( aToken->IsSameAs( wxT( "CURRENT_DATE" ) ) )
        {
            *aToken = TITLE_BLOCK::GetCurrentDate();
            return true;
        }
        else if( aToken->IsSameAs( wxT( "CURRENT_TIME_HH_MM_SS" ) ) )
        {
            *aToken = TITLE_BLOCK::GetCurrentTimeHHMMSS();
            return true;
        }
        else if( aToken->IsSameAs( wxT( "CURRENT_TIME_LOCALE" ) ) )
        {
            *aToken = TITLE_BLOCK::GetCurrentTimeLocale();
            return true;
        }
        else if( aToken->IsSameAs( wxT( "VCSHASH" ) ) || aToken->IsSameAs( wxT( "VCSSHORTHASH" ) ) )
        {
            *aToken = KIGIT::PROJECT_GIT_UTILS::GetCurrentHash( GetProjectFullName(),
                                                                aToken->IsSameAs( wxT( "VCSSHORTHASH" ) ) );
            return true;
        }

        auto it = m_file->m_TextVars.find( *aToken );

        if( it == m_file->m_TextVars.end() )
            return false;

        *aToken = it->second;
        return true;
    }

private:
    std::unique_ptr<PROJECT_FILE>           m_file;
    std::unique_ptr<PROJECT_LOCAL_SETTINGS> m_localSettings;
    wxFileName                              m_fullName;
};


struct DRC_CHECK_BOARD_SETTINGS_DATA
{
    wxString                               m_fileName;
    wxString                               m_projectFullName;
    std::unique_ptr<BOARD_DESIGN_SETTINGS> m_designSettings;
    std::shared_ptr<NET_SETTINGS>          m_netSettings;

    /// Chain-derived net class patterns, which the net settings' JSON form does not carry
    std::vector<std::tuple<NET_CHAIN_SOURCE, wxString, wxString>> m_chainPatterns;

    std::unique_ptr<COMPONENT_CLASS_SETTINGS> m_componentClassSettings;
    std::unique_ptr<TUNING_PROFILES>          m_tuningProfiles;
    std::map<wxString, wxString>              m_projectTextVars;
    std::map<wxString, wxString>              m_properties;
    LSET                                      m_enabledLayers;
    std::map<int, LAYER>                      m_layers;
    PAGE_INFO                                 m_page;
    TITLE_BLOCK                               m_titleBlock;
    PCB_PLOT_PARAMS                           m_plotOptions; ///< read by no check, but part of the board's file
    wxString                                  m_currentVariant;
    std::vector<wxString>                     m_variantNames;
    std::map<wxString, wxString>              m_variantDescriptions;
    bool                                      m_legacyTeardrops = false;
    EMBEDDED_FILES                            m_embeddedFiles;
    LSET                                      m_visibleLayers;
    GAL_SET                                   m_visibleElements;
    int                                       m_outlinesChainingEpsilon = 0;
    int                                       m_fileFormatVersion = 0;
    BOARD_USE                                 m_boardUse = BOARD_USE::NORMAL;
    std::vector<DRC_CHECK_BOARD_NET>          m_nets;
    wxFileName                                m_rulesPath;
};


namespace
{

DRC_CHECK_BOARD_NET describeNet( const NETINFO_ITEM& aNet )
{
    DRC_CHECK_BOARD_NET net;

    net.m_name = aNet.GetNetname();
    net.m_code = aNet.GetNetCode();
    net.m_chain = aNet.GetNetChain();
    net.m_terminalPads = { aNet.GetTerminalPadUuid( 0 ), aNet.GetTerminalPadUuid( 1 ) };
    net.m_isCurrent = aNet.IsCurrent();
    return net;
}


/// The item on the board itself that holds @a aItem: a pad's footprint, a cell's table, or the item
const BOARD_ITEM* topLevelItem( const BOARD_ITEM* aItem )
{
    while( EDA_ITEM* parent = aItem->GetParent() )
    {
        if( parent->Type() == PCB_T || !parent->IsBOARD_ITEM() )
            break;

        aItem = static_cast<const BOARD_ITEM*>( parent );
    }

    return aItem;
}


bool isGroup( const BOARD_ITEM* aItem )
{
    return aItem->Type() == PCB_GROUP_T || aItem->Type() == PCB_GENERATOR_T;
}


/// Every item on the board itself, in the order of its containers
std::vector<const BOARD_ITEM*> topLevelItems( const BOARD& aBoard )
{
    std::vector<const BOARD_ITEM*> items;

    items.reserve( aBoard.Footprints().size() + aBoard.Tracks().size() + aBoard.Zones().size()
                   + aBoard.Drawings().size() + aBoard.Groups().size() + aBoard.Generators().size() );

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
        items.push_back( footprint );

    for( const PCB_TRACK* track : aBoard.Tracks() )
        items.push_back( track );

    for( const ZONE* zone : aBoard.Zones() )
        items.push_back( zone );

    for( const BOARD_ITEM* drawing : aBoard.Drawings() )
        items.push_back( drawing );

    for( const PCB_POINT* point : aBoard.Points() )
        items.push_back( point );

    for( const PCB_CONSTRAINT* constraint : aBoard.Constraints() )
        items.push_back( constraint );

    for( const PCB_GENERATOR* generator : aBoard.Generators() )
        items.push_back( generator );

    for( const PCB_GROUP* group : aBoard.Groups() )
        items.push_back( group );

    return items;
}

/// The board's list that holds a top-level item of type @a aType (BOARD::Add())
int listOf( KICAD_T aType )
{
    switch( aType )
    {
    case PCB_TRACE_T:
    case PCB_ARC_T:
    case PCB_VIA_T: return 0;
    case PCB_FOOTPRINT_T: return 1;
    case PCB_ZONE_T: return 2;
    case PCB_GROUP_T: return 3;
    case PCB_GENERATOR_T: return 4;
    case PCB_CONSTRAINT_T: return 5;
    case PCB_POINT_T: return 6;
    default: return 7;
    }
}


template <typename LIST>
void indexList( const LIST& aList, std::unordered_map<const BOARD_ITEM*, size_t>& aIndex )
{
    size_t position = 0;

    for( const auto* item : aList )
        aIndex[item] = position++;
}


/// The position of each item in its list (listOf()), the order in which checks visit and report them
std::unordered_map<const BOARD_ITEM*, size_t> indexLists( const BOARD& aBoard, const std::set<int>& aLists )
{
    std::unordered_map<const BOARD_ITEM*, size_t> index;

    for( int list : aLists )
    {
        switch( list )
        {
        case 0: indexList( aBoard.Tracks(), index ); break;
        case 1: indexList( aBoard.Footprints(), index ); break;
        case 2: indexList( aBoard.Zones(), index ); break;
        case 3: indexList( aBoard.Groups(), index ); break;
        case 4: indexList( aBoard.Generators(), index ); break;
        case 5: indexList( aBoard.Constraints(), index ); break;
        case 6: indexList( aBoard.Points(), index ); break;
        default: indexList( aBoard.Drawings(), index ); break;
        }
    }

    return index;
}

} // namespace


DRC_CHECK_BOARD_SETTINGS::DRC_CHECK_BOARD_SETTINGS() :
        m_data( std::make_unique<DRC_CHECK_BOARD_SETTINGS_DATA>() )
{
}


DRC_CHECK_BOARD_SETTINGS::~DRC_CHECK_BOARD_SETTINGS() = default;


std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> DRC_CHECK_BOARD_SETTINGS::Capture( BOARD&            aBoard,
                                                                             const wxFileName& aRulesPath )
{
    std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> settings( new DRC_CHECK_BOARD_SETTINGS() );
    DRC_CHECK_BOARD_SETTINGS_DATA&            data = *settings->m_data;
    BOARD_DESIGN_SETTINGS&                    designSettings = aBoard.GetDesignSettings();

    data.m_fileName = aBoard.GetFileName();
    data.m_rulesPath = aRulesPath;

    // The copy constructor leaves the copy detached from the project file; it shares the net settings, which are
    // copied apart below
    data.m_designSettings = std::make_unique<BOARD_DESIGN_SETTINGS>( designSettings );
    data.m_netSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

    if( designSettings.m_NetSettings )
    {
        data.m_netSettings->CopyFrom( *designSettings.m_NetSettings );

        for( const auto& [source, patterns] : designSettings.m_NetSettings->GetChainPatternAssignments() )
        {
            for( const auto& [matcher, netclass] : patterns )
            {
                if( matcher )
                    data.m_chainPatterns.emplace_back( source, matcher->GetPattern(), netclass );
            }
        }
    }

    data.m_designSettings->m_NetSettings = data.m_netSettings;

    data.m_componentClassSettings = std::make_unique<COMPONENT_CLASS_SETTINGS>( nullptr, "" );
    data.m_tuningProfiles = std::make_unique<TUNING_PROFILES>( nullptr, "" );

    if( PROJECT* project = aBoard.GetProject() )
    {
        PROJECT_FILE& projectFile = project->GetProjectFile();

        data.m_projectFullName = project->GetProjectFullName();
        data.m_projectTextVars = project->GetTextVars();

        if( const std::shared_ptr<COMPONENT_CLASS_SETTINGS>& classes = projectFile.ComponentClassSettings() )
        {
            data.m_componentClassSettings->SetEnableSheetComponentClasses( classes->GetEnableSheetComponentClasses() );

            for( const COMPONENT_CLASS_ASSIGNMENT_DATA& assignment : classes->GetComponentClassAssignments() )
                data.m_componentClassSettings->AddComponentClassAssignment( assignment );
        }

        if( const std::shared_ptr<TUNING_PROFILES>& profiles = projectFile.TuningProfileParameters() )
        {
            for( const TUNING_PROFILE& profile : profiles->GetTuningProfiles() )
                data.m_tuningProfiles->AddTuningProfile( TUNING_PROFILE( profile ) );
        }
    }

    data.m_properties = aBoard.GetProperties();
    data.m_enabledLayers = aBoard.GetEnabledLayers();
    data.m_layers = aBoard.GetLayerDescrs();
    data.m_page = aBoard.GetPageSettings();
    data.m_titleBlock = aBoard.GetTitleBlock();
    data.m_plotOptions = aBoard.GetPlotOptions();
    data.m_currentVariant = aBoard.GetCurrentVariant();
    data.m_variantNames = aBoard.GetVariantNames();

    for( const wxString& variant : data.m_variantNames )
        data.m_variantDescriptions[variant] = aBoard.GetVariantDescription( variant );

    data.m_legacyTeardrops = aBoard.LegacyTeardrops();
    data.m_visibleLayers = aBoard.GetVisibleLayers();
    data.m_visibleElements = aBoard.GetVisibleElements();
    data.m_embeddedFiles = *aBoard.GetEmbeddedFiles();
    data.m_outlinesChainingEpsilon = aBoard.GetOutlinesChainingEpsilon();
    data.m_fileFormatVersion = aBoard.GetFileFormatVersionAtLoad();
    data.m_boardUse = aBoard.GetBoardUse();

    for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
        data.m_nets.push_back( describeNet( *net ) );

    std::sort( data.m_nets.begin(), data.m_nets.end(),
               []( const DRC_CHECK_BOARD_NET& aFirst, const DRC_CHECK_BOARD_NET& aSecond )
               {
                   return aFirst.m_code < aSecond.m_code;
               } );

    return settings;
}


DRC_CHECK_BOARD_CHANGES::DRC_CHECK_BOARD_CHANGES() = default;


DRC_CHECK_BOARD_CHANGES::~DRC_CHECK_BOARD_CHANGES() = default;


void DRC_CHECK_BOARD_CHANGES::addNet( const NETINFO_ITEM& aNet )
{
    auto [it, added] = m_netIndex.try_emplace( aNet.GetNetname(), m_nets.size() );

    if( added )
        m_nets.push_back( describeNet( aNet ) );
}


void DRC_CHECK_BOARD_CHANGES::addItem( const BOARD_ITEM* aItem )
{
    ITEM entry;

    entry.m_copy.reset( static_cast<BOARD_ITEM*>( aItem->Clone() ) );

    BOARD_ITEM* copy = entry.m_copy.get();

    if( EDA_GROUP* group = aItem->GetParentGroup() )
        entry.m_group = group->AsEdaItem()->m_Uuid;

    // Nothing in the copy may point back into the board: the parent, the group, a group's members, the nets and the
    // footprints' component classes are all recorded by id or name instead
    copy->SetParent( nullptr );
    copy->SetParentGroup( nullptr );

    if( isGroup( copy ) )
    {
        PCB_GROUP* group = static_cast<PCB_GROUP*>( copy );

        entry.m_members = group->GetGroupMemberIds();

        // The members are the board's: forget them without touching them, as RemoveAll() would
        group->GetItems().clear();
    }

    auto detach = [&]( BOARD_ITEM* aChild )
    {
        if( aChild->IsConnected() )
        {
            BOARD_CONNECTED_ITEM* connected = static_cast<BOARD_CONNECTED_ITEM*>( aChild );

            if( NETINFO_ITEM* net = connected->GetNet() )
            {
                entry.m_nets.emplace_back( connected, net->GetNetname() );
                addNet( *net );
            }

            connected->BOARD_CONNECTED_ITEM::SetNet( nullptr );
        }

        if( aChild->Type() == PCB_FOOTPRINT_T )
        {
            FOOTPRINT*            footprint = static_cast<FOOTPRINT*>( aChild );
            std::vector<wxString> names;

            if( const COMPONENT_CLASS* staticClass = footprint->GetStaticComponentClass() )
            {
                for( const COMPONENT_CLASS* constituent : staticClass->GetConstituentClasses() )
                    names.push_back( constituent->GetName() );
            }

            entry.m_componentClasses.emplace_back( footprint, std::move( names ) );
            footprint->SetStaticComponentClass( nullptr );
        }
    };

    detach( copy );
    copy->RunOnChildren( detach, RECURSE_MODE::RECURSE );

    m_items.push_back( std::move( entry ) );
}


std::unique_ptr<DRC_CHECK_BOARD_CHANGES> DRC_CHECK_BOARD_CHANGES::Capture( const BOARD&                    aBoard,
                                                                           const std::vector<BOARD_ITEM*>& aAdded,
                                                                           const std::vector<BOARD_ITEM*>& aRemoved,
                                                                           const std::vector<BOARD_ITEM*>& aChanged )
{
    std::unique_ptr<DRC_CHECK_BOARD_CHANGES> changes( new DRC_CHECK_BOARD_CHANGES() );
    std::unordered_set<const BOARD_ITEM*>    removed;
    std::vector<const BOARD_ITEM*>           touched;
    std::unordered_set<const BOARD_ITEM*>    touchedSet;

    auto touch = [&]( const BOARD_ITEM* aItem )
    {
        if( touchedSet.insert( aItem ).second )
            touched.push_back( aItem );
    };

    for( const BOARD_ITEM* item : aRemoved )
    {
        if( !item || item->Type() == PCB_MARKER_T )
            continue;

        if( item->Type() == PCB_NETINFO_T )
        {
            changes->m_removedNets.push_back( static_cast<const NETINFO_ITEM*>( item )->GetNetname() );
            continue;
        }

        const BOARD_ITEM* top = topLevelItem( item );

        // A pad or a field taken from a footprint changes the footprint
        if( top == item )
            removed.insert( item );
        else
            touch( top );
    }

    for( const std::vector<BOARD_ITEM*>* list : { &aAdded, &aChanged } )
    {
        for( const BOARD_ITEM* item : *list )
        {
            if( !item || item->Type() == PCB_MARKER_T )
                continue;

            if( item->Type() == PCB_NETINFO_T )
            {
                const NETINFO_ITEM* net = static_cast<const NETINFO_ITEM*>( item );

                // A changed net replaces what an item of the change may have recorded of it
                changes->m_netIndex.erase( net->GetNetname() );
                std::erase_if( changes->m_nets,
                               [&]( const DRC_CHECK_BOARD_NET& aNet )
                               {
                                   return aNet.m_name == net->GetNetname();
                               } );

                for( size_t ii = 0; ii < changes->m_nets.size(); ++ii )
                    changes->m_netIndex[changes->m_nets[ii].m_name] = ii;

                changes->addNet( *net );
                continue;
            }

            touch( topLevelItem( item ) );
        }
    }

    for( const BOARD_ITEM* item : removed )
        changes->m_removed.push_back( item->m_Uuid );

    std::erase_if( touched,
                   [&]( const BOARD_ITEM* aItem )
                   {
                       return removed.contains( aItem ) || aItem->GetParent() != &aBoard;
                   } );

    // Where each item now stands in its list: an undo puts an item first, and checks report in list order
    std::set<int> lists;

    for( const BOARD_ITEM* item : touched )
        lists.insert( listOf( item->Type() ) );

    std::unordered_map<const BOARD_ITEM*, size_t> index = indexLists( aBoard, lists );

    for( const BOARD_ITEM* item : touched )
    {
        changes->addItem( item );
        changes->m_items.back().m_index = index[item];
    }

    return changes;
}


std::unique_ptr<DRC_CHECK_BOARD_CHANGES> DRC_CHECK_BOARD_CHANGES::CaptureAll( const BOARD& aBoard )
{
    std::unique_ptr<DRC_CHECK_BOARD_CHANGES> changes( new DRC_CHECK_BOARD_CHANGES() );
    std::vector<const BOARD_ITEM*>           items = topLevelItems( aBoard );

    changes->m_items.reserve( items.size() );

    for( const BOARD_ITEM* item : items )
        changes->addItem( item );

    return changes;
}


DRC_CHECK_BOARD::DRC_CHECK_BOARD( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings,
                                  std::unique_ptr<DRC_CHECK_BOARD_CHANGES>  aItems ) :
        m_project( std::make_unique<DRC_CHECK_PROJECT>() ),
        m_board( std::make_unique<BOARD>() )
{
    m_board->SetProject( m_project.get(), true );
    m_board->GetDesignSettings().m_NetSettings = m_project->GetProjectFile().NetSettings();

    m_engine = std::make_shared<DRC_ENGINE>( m_board.get(), &m_board->GetDesignSettings() );
    m_board->GetDesignSettings().m_DRCEngine = m_engine;

    // The settings first, then every item in the board's order, added at the end as loading a file does
    applySettings( *aSettings->m_data );
    applyNets( aItems->m_nets );

    std::vector<BOARD_ITEM*> added;

    added.reserve( aItems->m_items.size() );

    for( DRC_CHECK_BOARD_CHANGES::ITEM& item : aItems->m_items )
    {
        resolveItem( item );
        added.push_back( item.m_copy.get() );
        m_board->Add( item.m_copy.release(), ADD_MODE::BULK_APPEND, true );
    }

    linkGroups( aItems->m_items, added );
    m_board->FinalizeBulkAdd( added );

    for( NETINFO_ITEM* net : m_board->GetNetInfo() )
        net->ResolveTerminalPads( m_board.get() );

    m_board->UpdateBoardOutline();
    m_board->BuildConnectivity();

    // Now that the footprints exist, the component classes that follow from their sheets can be made
    m_board->SynchronizeComponentClasses( std::unordered_set<wxString>() );
    m_board->GetComponentClassManager().InvalidateComponentClasses();
    m_board->GetComponentClassManager().RebuildRequiredCaches();

    // And the rules read, which can name items
    m_engine->InitEngine( m_rulesPath );
}


DRC_CHECK_BOARD::~DRC_CHECK_BOARD()
{
    // The design settings' net settings belong to the project file: let go of them before the project goes
    m_board->GetDesignSettings().m_DRCEngine.reset();
    m_engine.reset();
    m_board->ClearProject();
    m_board.reset();
}


std::unique_ptr<DRC_CHECK_BOARD> DRC_CHECK_BOARD::Build( BOARD& aBoard, const wxFileName& aRulesPath )
{
    return std::make_unique<DRC_CHECK_BOARD>( DRC_CHECK_BOARD_SETTINGS::Capture( aBoard, aRulesPath ),
                                              DRC_CHECK_BOARD_CHANGES::CaptureAll( aBoard ) );
}


void DRC_CHECK_BOARD::applySettings( DRC_CHECK_BOARD_SETTINGS_DATA& aData )
{
    PROJECT_FILE&                  projectFile = m_project->GetProjectFile();
    std::shared_ptr<NET_SETTINGS>& netSettings = projectFile.NetSettings();
    BOARD_DESIGN_SETTINGS&         designSettings = m_board->GetDesignSettings();

    m_project->SetFullName( aData.m_projectFullName );
    projectFile.m_TextVars = aData.m_projectTextVars;

    netSettings->CopyFrom( *aData.m_netSettings );

    for( const auto& [source, pattern, netclass] : aData.m_chainPatterns )
        netSettings->SetChainPatternAssignment( source, pattern, netclass );

    std::shared_ptr<COMPONENT_CLASS_SETTINGS>& classes = projectFile.ComponentClassSettings();

    classes->ClearComponentClassAssignments();
    classes->SetEnableSheetComponentClasses( aData.m_componentClassSettings->GetEnableSheetComponentClasses() );

    for( const COMPONENT_CLASS_ASSIGNMENT_DATA& assignment :
         aData.m_componentClassSettings->GetComponentClassAssignments() )
    {
        classes->AddComponentClassAssignment( assignment );
    }

    TUNING_PROFILES* profiles = projectFile.TuningProfileParameters().get();

    profiles->ClearTuningProfiles();

    for( const TUNING_PROFILE& profile : aData.m_tuningProfiles->GetTuningProfiles() )
        profiles->AddTuningProfile( TUNING_PROFILE( profile ) );

    // The engine and the net settings are the check board's own, whatever the copied settings say
    m_board->SetDesignSettings( *aData.m_designSettings );
    designSettings.m_NetSettings = netSettings;
    designSettings.m_DRCEngine = m_engine;

    m_board->SetFileName( aData.m_fileName );
    m_board->SetEnabledLayers( aData.m_enabledLayers );

    for( const auto& [layer, descr] : aData.m_layers )
        m_board->SetLayerDescr( ToLAYER_ID( layer ), descr );

    m_board->SetPageSettings( aData.m_page );
    m_board->SetTitleBlock( aData.m_titleBlock );
    m_board->SetPlotOptions( aData.m_plotOptions );
    m_board->SetProperties( aData.m_properties );
    m_board->SetVariantNames( aData.m_variantNames );

    for( const auto& [variant, description] : aData.m_variantDescriptions )
        m_board->SetVariantDescription( variant, description );

    m_board->SetCurrentVariant( aData.m_currentVariant );
    m_board->SetLegacyTeardrops( aData.m_legacyTeardrops );
    m_board->SetVisibleLayers( aData.m_visibleLayers );
    m_board->SetVisibleElements( aData.m_visibleElements );
    *m_board->GetEmbeddedFiles() = aData.m_embeddedFiles;
    m_board->SetOutlinesChainingEpsilon( aData.m_outlinesChainingEpsilon );
    m_board->SetFileFormatVersionAtLoad( aData.m_fileFormatVersion );
    m_board->SetBoardUse( aData.m_boardUse );

    applyNets( aData.m_nets );

    // Nets the board no longer has, and that no item of the copy uses
    std::set<wxString> names;

    for( const DRC_CHECK_BOARD_NET& net : aData.m_nets )
        names.insert( net.m_name );

    std::vector<wxString> gone;

    for( NETINFO_ITEM* net : m_board->GetNetInfo() )
    {
        if( net->GetNetCode() > 0 && !names.contains( net->GetNetname() ) )
            gone.push_back( net->GetNetname() );
    }

    removeNets( gone );

    for( NETINFO_ITEM* net : m_board->GetNetInfo() )
        net->ResolveTerminalPads( m_board.get() );

    m_board->SynchronizeNetsAndNetClasses( false );
    m_board->SynchronizeComponentClasses( std::unordered_set<wxString>() );
    m_board->GetComponentClassManager().InvalidateComponentClasses();
    m_board->SynchronizeTuningProfileProperties();

    m_rulesPath = aData.m_rulesPath;
}


void DRC_CHECK_BOARD::applyNets( const std::vector<DRC_CHECK_BOARD_NET>& aNets )
{
    const std::shared_ptr<NET_SETTINGS>& netSettings = m_board->GetDesignSettings().m_NetSettings;
    bool                                 chainsChanged = false;

    for( const DRC_CHECK_BOARD_NET& data : aNets )
    {
        NETINFO_ITEM* net = m_board->FindNet( data.m_name );

        if( !net )
        {
            // The board's code when it is free, which it is while the copy has the board's nets
            int code = m_board->FindNet( data.m_code ) ? -1 : data.m_code;

            net = new NETINFO_ITEM( m_board.get(), data.m_name, code );
            m_board->Add( net, ADD_MODE::BULK_APPEND, true );
            net->SetNetClass( netSettings->GetEffectiveNetClass( data.m_name ) );
        }

        chainsChanged |= net->GetNetChain() != data.m_chain;
        net->SetNetChain( data.m_chain );
        net->SetTerminalPadUuid( 0, data.m_terminalPads[0] );
        net->SetTerminalPadUuid( 1, data.m_terminalPads[1] );
        net->SetIsCurrent( data.m_isCurrent );
    }

    if( chainsChanged )
        m_board->SynchronizeNetsAndNetClasses( false );
}


void DRC_CHECK_BOARD::removeNets( const std::vector<wxString>& aNames )
{
    std::unordered_set<const NETINFO_ITEM*> used;

    if( aNames.empty() )
        return;

    for( BOARD_CONNECTED_ITEM* item : m_board->AllConnectedItems() )
        used.insert( item->GetNet() );

    for( const wxString& name : aNames )
    {
        NETINFO_ITEM* net = m_board->FindNet( name );

        if( !net || net->GetNetCode() <= 0 || used.contains( net ) )
            continue;

        m_board->Remove( net, REMOVE_MODE::BULK );
        delete net;
    }
}


void DRC_CHECK_BOARD::resolveItem( DRC_CHECK_BOARD_CHANGES::ITEM& aItem )
{
    for( const auto& [connected, name] : aItem.m_nets )
    {
        NETINFO_ITEM* net = m_board->FindNet( name );

        wxCHECK2_MSG( net, net = m_board->FindNet( NETINFO_LIST::UNCONNECTED ),
                      wxT( "A change named a net the check board does not have" ) );
        connected->SetNet( net );
    }

    for( const auto& [footprint, names] : aItem.m_componentClasses )
    {
        footprint->ResolveComponentClassNames( m_board.get(),
                                               std::unordered_set<wxString>( names.begin(), names.end() ) );
        footprint->InvalidateComponentClassCache();
    }

    aItem.m_nets.clear();
    aItem.m_componentClasses.clear();
}


void DRC_CHECK_BOARD::linkGroups( const std::vector<DRC_CHECK_BOARD_CHANGES::ITEM>& aItems,
                                  const std::vector<BOARD_ITEM*>&                   aOnBoard )
{
    // Each group takes its members again (they are all on the board by now), then each item joins its own group
    for( size_t ii = 0; ii < aItems.size(); ++ii )
    {
        if( !isGroup( aOnBoard[ii] ) )
            continue;

        PCB_GROUP* group = static_cast<PCB_GROUP*>( aOnBoard[ii] );

        for( const KIID& memberId : aItems[ii].m_members )
        {
            if( BOARD_ITEM* member = m_board->ResolveItem( memberId, true ) )
                group->AddItem( member );
        }
    }

    for( size_t ii = 0; ii < aItems.size(); ++ii )
    {
        BOARD_ITEM* item = aOnBoard[ii];
        EDA_GROUP*  current = item->GetParentGroup();
        KIID        currentId = current ? current->AsEdaItem()->m_Uuid : niluuid;

        if( currentId == aItems[ii].m_group )
            continue;

        if( current )
            current->RemoveItem( item );

        BOARD_ITEM* group = m_board->ResolveItem( aItems[ii].m_group, true );

        if( group && isGroup( group ) )
            static_cast<PCB_GROUP*>( group )->AddItem( item );
    }
}


void DRC_CHECK_BOARD::Apply( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings )
{
    // Outside an edit: what the settings change, the trees cannot know, so they are dropped
    applySettings( *aSettings->m_data );
    m_board->IncrementTimeStamp();
    m_engine->InitEngine( m_rulesPath );
    ++m_generation;
}


void DRC_CHECK_BOARD::Apply( std::unique_ptr<DRC_CHECK_BOARD_CHANGES> aChanges )
{
    // What the edit takes off the board, freed when it has ended (BOARD::DRC_TREES_EDIT)
    std::vector<std::unique_ptr<BOARD_ITEM>> freed;
    bool                                     outlineChanged = false;
    bool                                     fillChanged = false;
    bool                                     implicitRulesChanged = false;

    auto noteItem = [&]( const BOARD_ITEM* aItem )
    {
        if( aItem->IsOnLayer( Edge_Cuts ) || aItem->Type() == PCB_FOOTPRINT_T )
            outlineChanged = true;

        if( aItem->Type() == PCB_ZONE_T && static_cast<const ZONE*>( aItem )->IsFilled() )
            fillChanged = true;

        if( DRC_ENGINE::IsImplicitRuleSource( aItem ) )
            implicitRulesChanged = true;
    };

    {
        BOARD::DRC_TREES_EDIT              edit( m_board.get() );
        std::shared_ptr<CONNECTIVITY_DATA> connectivity = m_board->GetConnectivity();

        m_board->IncrementTimeStamp();
        applyNets( aChanges->m_nets );

        for( const KIID& id : aChanges->m_removed )
        {
            BOARD_ITEM* item = m_board->ResolveItem( id, true );

            if( !item || item->GetParent() != m_board.get() )
                continue;

            noteItem( item );

            if( isGroup( item ) )
                static_cast<PCB_GROUP*>( item )->RemoveAll();

            m_board->Remove( item, REMOVE_MODE::BULK );
            freed.emplace_back( item );
        }

        std::vector<BOARD_ITEM*> onBoard;

        for( DRC_CHECK_BOARD_CHANGES::ITEM& entry : aChanges->m_items )
        {
            resolveItem( entry );

            BOARD_ITEM* copy = entry.m_copy.get();
            BOARD_ITEM* existing = m_board->ResolveItem( copy->m_Uuid, true );

            noteItem( copy );

            // The copy replaces the item rather than swapping its data in: a footprint's swap re-adds its pads and
            // drawings in reverse order, and checks report in that order.  Its place in the board's lists and its
            // group are put right below.
            if( existing && existing->GetParent() == m_board.get() )
            {
                noteItem( existing );

                if( isGroup( existing ) )
                    static_cast<PCB_GROUP*>( existing )->RemoveAll();

                connectivity->MarkItemNetAsDirty( existing );
                m_board->Remove( existing, REMOVE_MODE::BULK );
                freed.emplace_back( existing );
            }

            m_board->Add( entry.m_copy.release(), ADD_MODE::BULK_INSERT );
            connectivity->MarkItemNetAsDirty( copy );
            onBoard.push_back( copy );
        }

        linkGroups( aChanges->m_items, onBoard );

        // Each list in the board's order: the items in it that the change did not touch are in the same order on
        // both, so putting each touched item where the board has it, first position first, makes the lists equal
        std::vector<std::tuple<int, size_t, BOARD_ITEM*>> positions;

        for( size_t ii = 0; ii < aChanges->m_items.size(); ++ii )
            positions.emplace_back( listOf( onBoard[ii]->Type() ), aChanges->m_items[ii].m_index, onBoard[ii] );

        std::sort( positions.begin(), positions.end(),
                   []( const auto& aFirst, const auto& aSecond )
                   {
                       return std::tie( std::get<0>( aFirst ), std::get<1>( aFirst ) )
                              < std::tie( std::get<0>( aSecond ), std::get<1>( aSecond ) );
                   } );

        for( const auto& [list, position, item] : positions )
            m_board->MoveToIndex( item, position );

        removeNets( aChanges->m_removedNets );

        if( !aChanges->m_nets.empty() )
        {
            for( const DRC_CHECK_BOARD_NET& data : aChanges->m_nets )
            {
                if( NETINFO_ITEM* net = m_board->FindNet( data.m_name ) )
                    net->ResolveTerminalPads( m_board.get() );
            }
        }

        // As a commit does: the classes, then the connectivity
        COMPONENT_CLASS_MANAGER& classes = m_board->GetComponentClassManager();

        classes.InvalidateComponentClasses();

        for( BOARD_ITEM* item : onBoard )
        {
            if( item->Type() == PCB_FOOTPRINT_T )
                classes.RebuildRequiredCaches( static_cast<FOOTPRINT*>( item ) );
        }

        connectivity->RecalculateRatsnest();

        if( outlineChanged )
            m_board->UpdateBoardOutline();

        // A fill changes which pads and vias flash on a layer, and the board drops its trees for a refill
        if( fillChanged )
            m_board->InvalidateDrcTrees();

        // The engine's implicit rules point at the keepout areas they were made from, and copy their layers and what
        // they disallow: an area added, taken off or replaced (a footprint's goes with it) has them made again, from
        // the board as it is now, before what the edit took off is freed.  Inside the edit, so the trees are kept.
        if( implicitRulesChanged )
            m_engine->InitEngine( m_rulesPath );

        m_board->IncrementTimeStamp();
    }

    ++m_generation;
}
