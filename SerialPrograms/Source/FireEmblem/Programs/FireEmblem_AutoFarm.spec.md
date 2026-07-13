# Fire Emblem — Auto Farm

Spec for [FireEmblem_AutoFarm.cpp](FireEmblem_AutoFarm.cpp) / [FireEmblem_AutoFarm.h](FireEmblem_AutoFarm.h).

## Purpose

Vision-driven Tempest Trial auto-farmer. Mashes `+` and reacts to four game screens (Battle-selection, Inter-battle, Start-battle, Ready-confirm) as they appear. Runs until manually stopped or until the `Max Battles` cap is hit.

## Prerequisites

The game **must be on the Tempest Trial map-selection page** when the program starts. The first action is `start_next_battle`, which navigates that menu. Starting from anywhere else desyncs the input sequence.

A capture card is required (`FeedbackType::REQUIRED`).

## State machine

Two lambdas drive the program:

- **`play_through_battle`** — inner loop. Each iteration checks the live frame against the four detectors in this order, then mashes `+` if nothing matched:
  - **Battle-selection** → return `true`. Outer loop runs `start_next_battle` and re-enters here.
  - **Inter-battle** (turn menu) → `Down ×2`, `A ×2` (selects Auto-Battle), settle 500 ms, return `false`.
  - **Start-battle** (prep menu, green "Fight!" button) → `A ×1` to select Fight! (opens the Ready? modal), settle 500 ms, return `false`.
  - **Ready-confirm** ("Ready? / Start / Cancel" modal) → `A ×1` to confirm the pre-highlighted Start, then poll until the modal clears (≤ 2 s) so the next sweep can't re-press A, return `false`.
  - None of the above → mash `+` for one 250 ms chunk and loop.
  - **Recovery path**: if no screen was detected for **2× the configured `+ Mash Duration`** (so a single long battle animation doesn't trip it), re-check all detectors once (a screen may have appeared during the last mash); if still nothing, the bot is almost certainly stuck in a menu the `Down ×2 A ×2` navigation opened by mistake (e.g. a unit's Item list). Fire `B ×5`, then `+ ×1` to back out and reopen the Auto-Battle turn menu, and return `false`. The next sweep re-detects Inter-battle and resumes. (Pressing `A` here would drill deeper into the wrong menu.)

- **`start_next_battle`** — `A ×3` (1 s release between A's). Runs once at program start, and again whenever `play_through_battle` returns `true`.

## UI options

| Option | Type | Default | Notes |
|---|---|---|---|
| Calibration Mode | bool | `false` | No inputs sent. Draws all four boxes and logs each RMSD every second. |
| Max Battles | unsigned int | `0` | Stop after this many battles started. `0` = run forever. |
| + Mash Duration | duration | `"15 s"` | Base mash window; recovery runs after twice this duration without a recognized screen. |
| Go Home When Done | bool | `false` | Runs when the cap fires or the program is stopped. |
| Status Update | notification | every 3600 s | — |
| Program Finish | notification | on completion | — |

## Hardcoded constants

Edit in [FireEmblem_AutoFarm.cpp](FireEmblem_AutoFarm.cpp), rebuild.

| Symbol | Value | Notes |
|---|---|---|
| `BATTLE_SELECT_IMAGE` | `"FireEmblem/Battle-selection.png"` | Map-pick screen. |
| `INTER_BATTLE_IMAGE` | `"FireEmblem/Inter-battle.png"` | In-battle turn menu. |
| `START_BATTLE_IMAGE` | `"FireEmblem/Start-battle.png"` | Prep menu (green "Fight!" button). |
| `READY_CONFIRM_IMAGE` | `"FireEmblem/Ready-confirm.png"` | "Ready? / Start / Cancel" modal. |
| `BATTLE_SELECT_BOX` | `{0.00, 0.00, 0.45, 0.08}` | Top-left "Tempest Trial" header. |
| `INTER_BATTLE_BOX` | `{0.045, 0.33, 0.18, 0.20}` | Time Crystal / Units / Auto-Battle menu. |
| `START_BATTLE_BOX` | `{0.06, 0.26, 0.25, 0.05}` | Green "Fight!" button (stable across battles). |
| `READY_CONFIRM_BOX` | `{0.42, 0.36, 0.28, 0.24}` | "Ready?" + Start/Cancel modal center. |
| `BATTLE_SELECT_MAX_RMSD` | `30.0` | Lower = stricter. Typical 10–50. |
| `INTER_BATTLE_MAX_RMSD` | `30.0` | — |
| `START_BATTLE_MAX_RMSD` | `30.0` | — |
| `READY_CONFIRM_MAX_RMSD` | `30.0` | — |

## Stats

| Counter | Increments |
|---|---|
| Battles Started | Initial `start_next_battle` plus each restart after a detected Battle-selection. |

## Tuning workflow

1. Save full-frame captures of the four target screens as `Battle-selection.png`, `Inter-battle.png`, `Start-battle.png`, `Ready-confirm.png` into `Resources/FireEmblem/` (next to the exe). The detector crops each to its `*_BOX` at match time.
2. Enable **Calibration Mode**, start the program with capture connected.
3. Walk the game through each of the four screens. Each line of the log shows four RMSD values. For each screen:
   - On the matching screen the relevant RMSD should be **low** (e.g. 5–25).
   - On other screens it should be **high** (e.g. 60–100).
4. Set each `*_MAX_RMSD` between the low and high — closer to the low for safety.
5. If the overlay rectangles don't hug the intended regions, edit the corresponding `*_BOX` values.
6. Disable Calibration Mode and run.

## Files

| Path | Role |
|---|---|
| [FireEmblem_AutoFarm.h](FireEmblem_AutoFarm.h) | Descriptor + program class declaration. |
| [FireEmblem_AutoFarm.cpp](FireEmblem_AutoFarm.cpp) | Implementation. |
| `Resources/FireEmblem/Battle-selection.png` | Reference image — ship next to the exe. |
| `Resources/FireEmblem/Inter-battle.png` | Reference image — ship next to the exe. |
| `Resources/FireEmblem/Start-battle.png` | Reference image — ship next to the exe. |
| `Resources/FireEmblem/Ready-confirm.png` | Reference image — ship next to the exe. |

## Limitations

- **Compile-time tuning.** Box coords and RMSD thresholds are hardcoded; tuning needs a rebuild.
- **Hard fail on missing image.** Any of the four reference files missing at startup aborts the program with the offending path.
- **Detection runs at chunk boundaries**, not every frame. Worst-case reaction lag is one mash chunk (250 ms) plus the time for a snapshot.
