/*  Fire Emblem Auto Farm
 *
 *  From: https://github.com/PokemonAutomation/
 *
 *  Tempest Trial auto-farmer. Vision-driven: mashes + and reacts to four screens
 *  (Battle-selection / Inter-battle / Start-battle / Ready-confirm) as they appear.
 *  See FireEmblem_AutoFarm.spec.md for the full state diagram.
 */

#include <optional>
#include <memory>
#include <vector>
#include "Common/Cpp/PrettyPrint.h"
#include "CommonFramework/Exceptions/OperationFailedException.h"
#include "CommonFramework/Globals.h"
#include "CommonFramework/ImageTypes/ImageRGB32.h"
#include "CommonFramework/Notifications/ProgramNotifications.h"
#include "CommonFramework/ProgramStats/StatsTracking.h"
#include "CommonFramework/VideoPipeline/VideoFeed.h"
#include "CommonFramework/VideoPipeline/VideoOverlayScopes.h"
#include "CommonTools/VisualDetectors/ImageMatchDetector.h"
#include "NintendoSwitch/Commands/NintendoSwitch_Commands_PushButtons.h"
#include "FireEmblem_AutoFarm.h"

namespace PokemonAutomation{
namespace NintendoSwitch{
namespace FireEmblem{

//  Detection constants. All boxes are fractions of frame size (0.0–1.0).
//  Tune via Calibration Mode then edit + rebuild.
namespace {
    const std::string BATTLE_SELECT_IMAGE = "FireEmblem/Battle-selection.png";
    const std::string INTER_BATTLE_IMAGE  = "FireEmblem/Inter-battle.png";
    const std::string START_BATTLE_IMAGE  = "FireEmblem/Start-battle.png";
    const std::string READY_CONFIRM_IMAGE = "FireEmblem/Ready-confirm.png";

    const ImageFloatBox BATTLE_SELECT_BOX{0.00,  0.00, 0.45, 0.08};   // "Tempest Trial" header
    const ImageFloatBox INTER_BATTLE_BOX {0.045, 0.33, 0.18, 0.20};   // Time Crystal / Units / Auto-Battle menu
    const ImageFloatBox START_BATTLE_BOX {0.06,  0.26, 0.25, 0.05};   // green "Fight!" button on the prep menu
    const ImageFloatBox READY_CONFIRM_BOX{0.42,  0.36, 0.28, 0.24};   // "Ready? / Start / Cancel" confirm modal

    //  RMSD match thresholds. Lower = stricter. Typical 10–50.
    constexpr double BATTLE_SELECT_MAX_RMSD = 30.0;
    constexpr double INTER_BATTLE_MAX_RMSD  = 30.0;
    constexpr double START_BATTLE_MAX_RMSD  = 30.0;
    constexpr double READY_CONFIRM_MAX_RMSD = 30.0;
}

AutoFarm_Descriptor::AutoFarm_Descriptor()
    : SingleSwitchProgramDescriptor(
        "FireEmblem:AutoFarm",
        "Fire Emblem", "Auto Farm",
        "",
        "Tempest Trial auto-farmer. Plays through battles by mashing + (interrupted early on Inter-battle), then Down x2, A x2. Re-enters new battles when the Battle-selection screen appears.",
        ProgramControllerClass::StandardController_NoRestrictions,
        FeedbackType::REQUIRED,
        AllowCommandsWhenRunning::DISABLE_COMMANDS
    )
{}

struct AutoFarm_Descriptor::Stats : public StatsTracker{
    Stats()
        : battles_started(m_stats["Battles Started"])
    {
        m_display_order.emplace_back("Battles Started");
    }
    std::atomic<uint64_t>& battles_started;
};
std::unique_ptr<StatsTracker> AutoFarm_Descriptor::make_stats() const{
    return std::unique_ptr<StatsTracker>(new Stats());
}

AutoFarm::AutoFarm()
    : CALIBRATION_MODE(
        "<b>Calibration Mode:</b><br>"
        "Tuning aid. When on, sends no inputs. Draws all four detection boxes on "
        "the live video and logs each RMSD every second. Use to pick box coordinates "
        "and thresholds, then edit them in code and rebuild.",
        LockMode::LOCK_WHILE_RUNNING,
        false
    )
    , MAX_BATTLES(
        "<b>Max Battles:</b><br>"
        "Safety cap. Stop after this many battles have been started. "
        "Zero = run forever (stop manually).",
        LockMode::UNLOCK_WHILE_RUNNING,
        0
    )
    , PLUS_DURATION(
        "<b>+ Mash Duration:</b><br>"
        "Base mash window. Recovery runs after twice this duration with no recognized screen.<br>"
        "15000 ms (15 s) is a good default.",
        LockMode::UNLOCK_WHILE_RUNNING,
        "15 s"
    )
    , GO_HOME_WHEN_DONE(false)
    , NOTIFICATION_STATUS_UPDATE("Status Update", true, false, std::chrono::seconds(3600))
    , NOTIFICATIONS({
        &NOTIFICATION_STATUS_UPDATE,
        &NOTIFICATION_PROGRAM_FINISH,
    })
{
    PA_ADD_OPTION(CALIBRATION_MODE);
    PA_ADD_OPTION(MAX_BATTLES);
    PA_ADD_OPTION(PLUS_DURATION);
    PA_ADD_OPTION(GO_HOME_WHEN_DONE);
    PA_ADD_OPTION(NOTIFICATIONS);
}

void AutoFarm::program(SingleSwitchProgramEnvironment& env, ProControllerContext& context){
    AutoFarm_Descriptor::Stats& stats = env.current_stats<AutoFarm_Descriptor::Stats>();

    using namespace std::chrono;

    auto load_reference = [&](const std::string& relative) -> std::shared_ptr<const ImageRGB32> {
        const std::string path = RESOURCE_PATH() + relative;
        env.log("Loading reference image: " + path);
        auto img = std::make_shared<ImageRGB32>(path);
        if (!*img){
            OperationFailedException::fire(
                ErrorReport::NO_ERROR_REPORT,
                "Reference image is missing or unreadable: " + path,
                env.console
            );
        }
        return img;
    };

    auto battle_select_ref = load_reference(BATTLE_SELECT_IMAGE);
    auto inter_battle_ref  = load_reference(INTER_BATTLE_IMAGE);
    auto start_battle_ref  = load_reference(START_BATTLE_IMAGE);
    auto ready_confirm_ref = load_reference(READY_CONFIRM_IMAGE);

    ImageMatchDetector battle_select_detector(
        battle_select_ref, BATTLE_SELECT_BOX, BATTLE_SELECT_MAX_RMSD, false, COLOR_RED
    );
    ImageMatchDetector inter_battle_detector(
        inter_battle_ref, INTER_BATTLE_BOX, INTER_BATTLE_MAX_RMSD, false, COLOR_GREEN
    );
    ImageMatchDetector start_battle_detector(
        start_battle_ref, START_BATTLE_BOX, START_BATTLE_MAX_RMSD, false, COLOR_MAGENTA
    );
    ImageMatchDetector ready_confirm_detector(
        ready_confirm_ref, READY_CONFIRM_BOX, READY_CONFIRM_MAX_RMSD, false, COLOR_BLUE
    );

    //  Every detection screen in one place: name, detector, box, threshold, and the
    //  colour its box is drawn in during Calibration Mode. Add a screen = one row.
    struct ScreenInfo {
        const char* name;
        ImageMatchDetector* detector;
        const ImageFloatBox* box;
        double max_rmsd;
        Color overlay_color;
    };
    const ScreenInfo SCREENS[] = {
        {"Battle-selection", &battle_select_detector, &BATTLE_SELECT_BOX, BATTLE_SELECT_MAX_RMSD, COLOR_YELLOW },
        {"Inter-battle",     &inter_battle_detector,  &INTER_BATTLE_BOX,  INTER_BATTLE_MAX_RMSD,  COLOR_CYAN   },
        {"Start-battle",     &start_battle_detector,  &START_BATTLE_BOX,  START_BATTLE_MAX_RMSD,  COLOR_MAGENTA},
        {"Ready-confirm",    &ready_confirm_detector, &READY_CONFIRM_BOX, READY_CONFIRM_MAX_RMSD, COLOR_BLUE   },
    };

    if (CALIBRATION_MODE){
        env.log("Calibration mode: drawing boxes, logging RMSD. No inputs will be sent.");
        std::vector<std::unique_ptr<OverlayBoxScope>> overlays;
        for (const ScreenInfo& screen : SCREENS){
            overlays.push_back(std::make_unique<OverlayBoxScope>(
                env.console.overlay(), *screen.box, screen.overlay_color
            ));
        }
        while (true){
            VideoSnapshot snapshot = env.console.video().snapshot();
            if (!snapshot){
                env.log("No video frame yet.");
                context.wait_for(seconds(1));
                continue;
            }
            std::string line = "RMSD:";
            for (const ScreenInfo& screen : SCREENS){
                line += "  " + std::string(screen.name) + " = " + tostr_default(screen.detector->rmsd(snapshot)) +
                        " (th " + tostr_default(screen.max_rmsd) + ")";
            }
            env.log(line);
            context.wait_for(seconds(1));
        }
    }

    const milliseconds plus_total = PLUS_DURATION;

    auto snap_and_detect = [&](ImageMatchDetector& d) -> bool {
        VideoSnapshot snapshot = env.console.video().snapshot();
        if (!snapshot) return false;
        return d.detect(snapshot);
    };
    auto check_for_battle_selection = [&]{ return snap_and_detect(battle_select_detector); };
    auto check_for_inter_battle     = [&]{ return snap_and_detect(inter_battle_detector); };
    auto check_for_start_battle     = [&]{ return snap_and_detect(start_battle_detector); };
    auto check_for_ready_confirm    = [&]{ return snap_and_detect(ready_confirm_detector); };

    //  Standard "tap" = 96 ms hold, 96 ms release, used for every in-reaction press.
    //  (start_next_battle needs longer releases and stays explicit below.)
    auto tap_a    = [&]{ pbf_press_button(context, BUTTON_A,    96ms, 96ms); };
    auto tap_b    = [&]{ pbf_press_button(context, BUTTON_B,    96ms, 96ms); };
    auto tap_plus = [&]{ pbf_press_button(context, BUTTON_PLUS, 96ms, 96ms); };
    auto tap_down = [&]{ pbf_press_dpad  (context, DPAD_DOWN,   96ms, 96ms); };

    //  Returns true when the Battle-selection screen is detected (battle ended).
    //  Returns false on any other exit; the outer loop will re-enter this and keep mashing.
    auto play_through_battle = [&]() -> bool {
        constexpr milliseconds mash_chunk{250ms};
        const uint64_t mash_chunks = std::max<uint64_t>(
            1,
            plus_total.count() / mash_chunk.count()
        );
        //  Recover only after 2x the mash duration with nothing recognized, so a
        //  single long battle animation doesn't trip the disruptive B x5 back-out.
        const uint64_t recovery_chunks = mash_chunks * 2;
        env.log("play_through_battle: up to " + tostr_u_commas(recovery_chunks) +
                " x " + tostr_u_commas(mash_chunk.count()) + "ms mash chunks before recovery.");

        //  Snapshot the live frame and react to whichever screen is up.
        //  Returns the play_through_battle result to propagate (true = restart,
        //  false = handled this iteration); nullopt if no screen matched.
        auto handle_current_screen = [&]() -> std::optional<bool> {
            if (check_for_battle_selection()) return true;

            if (check_for_inter_battle()){
                env.log("Inter-battle detected. Down x2, A x2 (selects Auto-Battle).");
                tap_down(); tap_down();
                tap_a();    tap_a();
                context.wait_for_all_requests();
                context.wait_for(500ms);  // settle, avoid re-triggering on the same frame
                return false;
            }

            if (check_for_start_battle()){
                env.log("Start-battle (prep menu, Fight! highlighted) detected. A to open confirm.");
                tap_a();  // select Fight! -> opens the Ready? modal, caught on the next sweep
                context.wait_for_all_requests();
                context.wait_for(500ms);
                return false;
            }

            if (check_for_ready_confirm()){
                env.log("Ready? confirm modal detected. A to Start.");
                tap_a();  // "Start" is pre-highlighted -> begins the battle
                context.wait_for_all_requests();
                //  Wait for the modal to clear so the next sweep doesn't re-press A
                //  on a screen that has already moved on.
                for (int i = 0; i < 8 && check_for_ready_confirm(); i++){
                    context.wait_for(250ms);
                }
                return false;
            }

            return std::nullopt;
        };

        for (uint64_t i = 0; i < recovery_chunks; i++){
            //  Check before mashing so we react to whatever screen is already up.
            if (std::optional<bool> result = handle_current_screen()) return *result;

            pbf_mash_button(context, BUTTON_PLUS, mash_chunk);
            context.wait_for_all_requests();
        }

        //  Re-check before the recovery: a screen change may have completed during
        //  the last mash chunk, so we don't fire recovery on a screen we can handle.
        if (std::optional<bool> result = handle_current_screen()) return *result;

        //  Nothing matched for the full mash duration -> almost certainly stuck in a
        //  menu the Down x2 A x2 auto-battle navigation opened by mistake (e.g. a
        //  unit's Item list). Back out with B x5, then + x1 to reopen the turn menu
        //  that has the Auto-Battle option. The next sweep re-detects Inter-battle
        //  and resumes. (Pressing A here instead would drill deeper into the menu.)
        env.log("No screen detected within mash duration. Recovery: B x5, + x1.");
        for (int i = 0; i < 5; i++){
            tap_b();
        }
        tap_plus();
        context.wait_for_all_requests();
        context.wait_for(500ms);
        return false;
    };

    auto start_next_battle = [&]{
        env.log("start_next_battle: A x3.");
        //  Long release between A's to absorb menu/dialog transitions.
        for (int i = 0; i < 3; i++){
            pbf_press_button(context, BUTTON_A, 96ms, 1000ms);
        }
        context.wait_for_all_requests();
    };

    //  Program starts on the Battle-selection screen; kick off the first battle.
    start_next_battle();
    stats.battles_started++;
    env.update_stats();

    auto cap_reached = [&]{
        return MAX_BATTLES != 0 && stats.battles_started >= MAX_BATTLES;
    };

    while (!cap_reached()){
        if (play_through_battle()){
            env.log("Battle ended. Starting next battle.");
            start_next_battle();
            stats.battles_started++;
            env.update_stats();
        }
        send_program_status_notification(env, NOTIFICATION_STATUS_UPDATE);
    }

    env.log("Battle cap reached.");
    GO_HOME_WHEN_DONE.run_end_of_program(context);
    send_program_finished_notification(env, NOTIFICATION_PROGRAM_FINISH);
}

}
}
}
