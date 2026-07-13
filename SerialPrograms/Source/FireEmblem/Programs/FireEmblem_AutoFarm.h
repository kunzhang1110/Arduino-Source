/*  Fire Emblem Auto Farm
 *
 *  From: https://github.com/PokemonAutomation/
 *
 */

#ifndef PokemonAutomation_FireEmblem_AutoFarm_H
#define PokemonAutomation_FireEmblem_AutoFarm_H

#include "Common/Cpp/Options/BooleanCheckBoxOption.h"
#include "Common/Cpp/Options/SimpleIntegerOption.h"
#include "Common/Cpp/Options/TimeDurationOption.h"
#include "CommonFramework/Notifications/EventNotificationsTable.h"
#include "NintendoSwitch/NintendoSwitch_SingleSwitchProgram.h"
#include "NintendoSwitch/Options/NintendoSwitch_GoHomeWhenDoneOption.h"

namespace PokemonAutomation{
namespace NintendoSwitch{
namespace FireEmblem{

class AutoFarm_Descriptor : public SingleSwitchProgramDescriptor{
public:
    AutoFarm_Descriptor();
    struct Stats;
    virtual std::unique_ptr<StatsTracker> make_stats() const override;
};

class AutoFarm : public SingleSwitchProgramInstance{
public:
    AutoFarm();
    virtual void program(SingleSwitchProgramEnvironment& env, ProControllerContext& context) override;

private:
    BooleanCheckBoxOption CALIBRATION_MODE;
    SimpleIntegerOption<uint32_t> MAX_BATTLES;
    MillisecondsOption PLUS_DURATION;
    GoHomeWhenDoneOption GO_HOME_WHEN_DONE;
    EventNotificationOption NOTIFICATION_STATUS_UPDATE;
    EventNotificationsOption NOTIFICATIONS;
};

}
}
}
#endif
