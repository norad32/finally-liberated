# Player guide

[Install](../README.md#install) · [Build](building.md) · [Game modes](game-modes.md) · [Keyboard shortcuts](keyboard-shortcuts.md) · [Unit stats](unit-stats.md)

## Game data

Without arguments, `finally-liberated` uses the first installation it finds:

1. The working directory, then the executable or AppImage folder.
2. Your profile's `data` folder.
3. `finally-liberated/data` under each `XDG_DATA_DIRS` entry (normally `/usr/local/share` and `/usr/share`).
4. `WH40K Final Liberation` in the GOG Games and GOG Galaxy folders under `WINEPREFIX`, then `~/.wine`, followed by `~/GOG Games`, `~/Games/Heroic` and `~/Games`.
5. Steam's `Final Liberation Warhammer Epic 40,000` folder. The search covers `STEAMROOT`, native, Flatpak and Snap installs and libraries in `steamapps/libraryfolders.vdf`.

The game creates a separate profile for options (`epic.ini`) and saves (`SAV`) in `$XDG_DATA_HOME/finally-liberated`, usually `~/.local/share/finally-liberated`.

### Choose an installation

To skip the search and keep your usual profile, set `FINALLY_LIBERATED_DATA`:

```sh
FINALLY_LIBERATED_DATA="/path/to/Final Liberation" finally-liberated
```

Or create a permanent link in your profile:

```sh
profile="${XDG_DATA_HOME:-$HOME/.local/share}/finally-liberated"
mkdir -p "$profile"
ln -sT "/path/to/Final Liberation" "$profile/data"
```

## Command line

Passing `DATA_ROOT` bypasses your profile.

```text
finally-liberated [DATA_ROOT [OPTIONS_INI [PRIVATE_SAVE_DIR]]]
```

| Argument | Purpose | If omitted |
| --- | --- | --- |
| `DATA_ROOT` | Original installation. Overrides `FINALLY_LIBERATED_DATA`. | Default profile and search order |
| `OPTIONS_INI` | Existing options file. It can be empty. | With `DATA_ROOT` alone, changes last until you quit. |
| `PRIVATE_SAVE_DIR` | Existing save folder. No symbolic links. | With `DATA_ROOT`, you can't save or load without this path. |

`finally-liberated --version` prints the version.

For a separate profile, supply all three paths:

```sh
profile="$HOME/Games/second-profile"
mkdir -p "$profile/SAV"
touch "$profile/epic.ini"
finally-liberated "/path/to/Final Liberation" "$profile/epic.ini" "$profile/SAV"
```

## Saves

Saves use the original format. Slot 0 is the autosave. To import a Windows save:

1. Copy the file from the original `SAV` folder to your profile's `SAV` folder. Keep the original as a backup.
2. Use a free slot number and a lower-case extension, for example `1.dat`.
3. Press `L` at the main menu and choose the save slot.

## Options

| Key | Default | Option |
| --- | ---: | --- |
| `MusicVol` | 100 | Music volume, 0–127 |
| `FX_Volume` | 127 | Effects volume, 0–127 |
| `MV_Volume` | 127 | Unit voices and movement sounds, 0–127 |
| `UseGrid` | 0 | Show the grid, 0 or 1 |
| `DoVideo` | 1 | Play cinematics, 0 or 1 |
| `WatchAI` | 0 | Follow the computer's units, 0 or 1 |
| `AutoSave` | 1 | Save automatically during battles, 0 or 1 |

## Troubleshooting

If the game closes straight away, run it from a terminal to see the error.

| Problem | Try this |
| --- | --- |
| `Cannot find the original` | Set `FINALLY_LIBERATED_DATA` to the original installation. Put quotes around paths with spaces. |
| `Cannot prepare a separate folder` | Check that you can write to the profile and that the profile, `SAV` and `epic.ini` aren't symbolic links. |
| `Cannot read asset` | Check that `DATA_ROOT` is the folder containing `BIN` and `DAT`, not one of its parents. |
| The AppImage reports a FUSE error | Add `--appimage-extract-and-run` before the other arguments. |
| The AppImage reports a missing `GLIBC` version | Your distribution is older than Ubuntu 26.04. [Build from source](building.md) instead. |
| A launcher reports an error when you quit | Normal exit returns status 1, as in the original game. Status 2 means startup or display failed. |

## Known issues

For multiplayer, use [hot-seat Quick Battle](game-modes.md#quick-battle).
Network play isn't available.

[Report a bug](../CONTRIBUTING.md#report-a-bug)
