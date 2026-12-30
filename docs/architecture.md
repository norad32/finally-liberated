# Architecture

`fl_game` manages the live session. The static libraries for rules, file
readers and rendering build without SDL or FFmpeg.

![Libraries and their dependencies, from the application down to fl_core](images/libraries.png)

## Boundaries

- Keep SDL headers in `src/app/main.cpp` and FFmpeg headers in `src/media/cinematic.cpp`. Only `fl_media` and `fl_game` need FFmpeg.
- No library may depend on `fl_game`. Inside it, campaign, save and interface code still depend on each other.
- `fl_battle` holds the battle rules. `tests/battle/headless/` needs only that library to run a battle between two computer armies.
- `src/battle_view/` and the sound handlers respond to battle events (`inc/fl/battle/event.hpp`) immediately. Delays can change random rolls.

## Battle steps

`loop.cpp` runs two battle timers:

- Every 10 ms, `tickAnimation()` in `animation.cpp` adjusts elapsed time for animation speed and calls `stepBattle()`. `StepView` lets the game draw mid-step, for example between shots and unit movement.
- Every 200 ms, `dispatchActivity()` checks whether the next action can start.

## Battle activities

Only `BattleActivityState` can change `Battle::activity`. Most activities end with their animation.

![Battle activities and what leads from one to the next](images/battle-activities.png)

Losses can occur during any activity, so their arrows start at the border.
After "Unit done", landing shots no longer trigger a pause.

The delay keeps counting down across activity changes. A pause ends only when it expires.

Saves record four activities: idle, moving routed units, handover and active moving barrages.

## Source layout

| Path | Contents |
| --- | --- |
| `inc/fl/` | Public headers |
| `src/` | Implementations and private headers, one folder per subsystem |
| `tests/` | [Tests](testing.md), mirroring `src/` |
| `assets/` | Menu artwork and the music resampling filter |
| `cmake/templates/` | Templates for generated headers |
| `packaging/` | [Package](building.md#packages) scripts and desktop files |

The build embeds the menu artwork, resampling filter and version in headers
under `build/<preset>/generated/fl/`.

## Diagrams

Edit the `.uxf` files in `docs/images/` with [UMLet](https://www.umlet.com/), then
export them:

```sh
UMLET_HOME=~/umlet docs/images/export.sh
```

