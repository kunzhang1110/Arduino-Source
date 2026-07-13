/*  Fire Emblem Panels
 *
 *  From: https://github.com/PokemonAutomation/
 *
 */

#include "FireEmblem_Panels.h"
#include "Programs/FireEmblem_AutoFarm.h"

namespace PokemonAutomation
{
    namespace NintendoSwitch
    {
        namespace FireEmblem
        {

            PanelListFactory::PanelListFactory()
                : PanelListDescriptor("Fire Emblem")
            {
            }

            std::vector<PanelEntry> PanelListFactory::make_panels() const
            {
                std::vector<PanelEntry> ret;

                ret.emplace_back("---- Farming ----");
                ret.emplace_back(make_single_switch_program<AutoFarm_Descriptor, AutoFarm>());

                return ret;
            }

        }
    }
}
