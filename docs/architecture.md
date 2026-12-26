# Architecture

The game is split into static libraries. Rules, data readers and drawing
build without SDL or FFmpeg. The live session, `fl_game`, ties them together.

![Libraries and their dependencies, from the application down to fl_core](images/libraries.png)

The diagram leaves out links already implied by a longer path. The
`CMakeLists.txt` in each source folder lists the exact dependencies.

## Boundaries

- Only `src/app/main.cpp` includes SDL headers, and only `src/media/movie.cpp` includes FFmpeg headers.
- No library may depend on `fl_game`. Of the libraries, only `fl_media` and `fl_game` need FFmpeg.
- The battle, campaign, save and interface code inside `fl_game` is still mutually dependent. Some calls into drawing and sound must stay synchronous because their timing affects random rolls and event order.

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

### Add a source file

Add the file to the `CMakeLists.txt` beside it. Independent code belongs in
the folder's own library. Code that needs the live session goes in `fl_game`
through `target_sources`. Prefer small inputs over passing the whole `Game`.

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
with right angles.
