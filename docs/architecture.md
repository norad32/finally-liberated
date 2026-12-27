# Architecture

The game is split into static libraries. Rules, data readers and drawing
build without SDL or FFmpeg. The live session, `fl_game`, ties them together.

![Libraries and their dependencies, from the application down to fl_core](images/libraries.png)

The diagram leaves out links already implied by a longer path. The
`CMakeLists.txt` in each source folder lists the exact dependencies.

## Boundaries

- Only `src/app/main.cpp` includes SDL headers, and only `src/media/movie.cpp` includes FFmpeg headers.
- No library may depend on `fl_game`. Of the libraries, only `fl_media` and `fl_game` need FFmpeg.
- `fl_battle` holds all battle rules and runs without a screen. `tests/battle/headless/` links to it alone and plays a battle between two computer armies.
- The rules report what happens as events (`inc/fl/battle/event.hpp`). `src/battle_view/` and the battle sounds listen and run at once, because their timing affects random rolls.
- The campaign, save and interface code inside `fl_game` is still mutually dependent.

## Battle steps

`stepBattle()` advances a battle by one step of 10 ms, and `dispatchPhase()` starts the next
action every 200 ms. In the game, `loop.cpp` calls both on time and `animation.cpp` draws
between the rules of a step through `StepView`. Without a screen, `advanceBattle()` does both.

## Battle phases

`Battle::phase` holds the current phase of a battle, and only its class `BattlePhase` can
change it. A phase timer checks it every 200 ms and starts the next action. Animations run on
their own 10 ms timer and end most phases.

![Battle phases and what leads from one to the next](images/battle-phases.png)

- **Losses can happen in any phase.** That's why their transitions start at the border. After "Unit done", landing shots no longer cause a pause.
- **The delay runs on its own.** It isn't reset when the phase changes, and only its end releases a pause.
- **Short redirected shots and Vortex missiles** keep the phase and delay they started from.
- **Saves** only hold idle, withdrawing, handover and active fields.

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

### Battle folders

| Folder in `src/battle/` | Job |
| --- | --- |
| `map/` | Tiles, terrain, buildings and lines of sight |
| `units/` | Armies, squads and weapon mounts |
| `movement/` | Orders, routes, steps and transports |
| `combat/` | Targets, hits, damage and losses |
| `weapons/` | One file per weapon effect |
| `ai/` | The computer's decisions |
| `deployment/` | Placing the armies |
| `turn/` | Commands, turns and battle steps |
| `session/` | Setup, clock and animation of the running battle, part of `fl_game` |

### Add a source file

Add the file to the `CMakeLists.txt` beside it. In `src/battle/` and `tests/battle/`, each
folder lists its own files with `target_sources`. Independent code belongs in
the folder's own library. Battle rules go in `fl_battle`. Code that needs the interface goes in `fl_game`
through `target_sources`. Prefer small inputs over passing the whole `Game`.

### Add a weapon effect

`WeaponEffect` in `inc/fl/io/catalog.hpp` names what each weapon does. An effect has its own
file in `src/battle/weapons/`, with its launch and its impact. `launch.cpp` calls it from a
`switch` without `default`, so the compiler reports an effect that is missing there.

## Platforms

`fl_platform` provides the operating system services declared in
`inc/fl/platform/`. [src/platform/CMakeLists.txt](../src/platform/CMakeLists.txt)
selects the implementation at configure time. Linux is the only one so far.
Native error codes and file handles stay inside the implementation.

## Diagrams

Edit the `.uxf` files in `docs/images/` with [UMLet](https://www.umlet.com/), then
export them:

```sh
UMLET_HOME=~/umlet docs/images/export.sh
```

The PNG files have a transparent background. Keep the grey lines and the light boxes
with dark text, so they can be read in light and dark mode. Draw connectors straight or
with right angles, and follow UML: components with dashed dependencies, states with
transitions labelled `event [condition] / action`.
