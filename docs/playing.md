# Player guide

[Install a package](../README.md#install) or [build the game](building.md) first.
For rules and controls, see [Game modes](game-modes.md),
[Keyboard shortcuts](keyboard-shortcuts.md) and [Unit stats](unit-stats.md).

## Game data

You need the original installation. It must contain `BIN`, `BNK`,
`CEL`, `DAT`, `MPP`, `VIDEO` and the other original files. Upper and lower
case don't matter. You don't need the CD, and `MUSIC` is optional.

Choose **Finally Liberated** from the Games menu, run `finally-liberated`
without arguments or open the AppImage. The game uses the first installation
it recognises in this order:

1. The current working directory, then the folder containing the executable or AppImage.
2. The `data` folder in your Finally Liberated profile.
3. `finally-liberated/data` in each directory in `XDG_DATA_DIRS`, normally `/usr/local/share` and `/usr/share`.
4. `WH40K Final Liberation` in the GOG Games and GOG Galaxy folders under `WINEPREFIX`, then `~/.wine`.
   Next it checks `~/GOG Games`, `~/Games/Heroic` and `~/Games` for the same folder.
5. Steam's `Final Liberation Warhammer Epic 40,000` folder, including additional
   libraries listed in `steamapps/libraryfolders.vdf`. The game checks `STEAMROOT`
   and the usual locations for native, Flatpak and Snap installations.

It reads the game files in place. Your profile is created under
`$XDG_DATA_HOME/finally-liberated` (normally `~/.local/share/finally-liberated`).
It contains `epic.ini` for options and `SAV` for saves. An existing profile is reused.

To choose a particular installation and still use the default profile, set
`FINALLY_LIBERATED_DATA`. This skips the search:

```sh
FINALLY_LIBERATED_DATA="/path/to/Final Liberation" finally-liberated
```

For a permanent shortcut, you can instead link the installation to your profile:

```sh
profile="${XDG_DATA_HOME:-$HOME/.local/share}/finally-liberated"
mkdir -p "$profile"
ln -sT "/path/to/Final Liberation" "$profile/data"
```

## Command line

```text
finally-liberated [DATA_ROOT [OPTIONS_INI [PRIVATE_SAVE_DIR]]]
```

| Argument | Purpose | If omitted |
| --- | --- | --- |
| `DATA_ROOT` | Original installation. Overrides `FINALLY_LIBERATED_DATA` and disables the automatic profile. | Automatic detection and default profile |
| `OPTIONS_INI` | Options file. It must already exist, but can be empty. | With `DATA_ROOT` alone, changes are lost on exit |
| `PRIVATE_SAVE_DIR` | Folder for saves. It must exist and can't be a symbolic link. | With explicit paths, saving and loading are unavailable |

`finally-liberated --version` prints the version.

For a separate profile, supply all three paths:

```sh
profile="$HOME/Games/second-profile"
mkdir -p "$profile/SAV"
touch "$profile/epic.ini"
finally-liberated "/path/to/Final Liberation" "$profile/epic.ini" "$profile/SAV"
```

## Saves

Saves are numbered files in the original format, such as `1.dat`.
Save slot 0 is the autosave.

To continue a game from the Windows version:

1. Copy the file from the original `SAV` folder into your profile's `SAV` folder. Keep the original as a backup.
2. Name it in lower case with an unused number, for example `1.dat`.
3. Press `L` at the main menu and choose the save slot.

## Options

Choose options on the Options screen in a campaign or battle. They are
stored in the `[Options]` section of your options file:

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

- **Upper-case save names:** if a save slot's file is named `1.DAT`, saving to that save slot creates a second file, `1.dat`. Neither can then be loaded. Rename imported saves to lower case.
- **Long lines in the options file:** a line over 255 characters can be misread as an option. Keep comments short.
- **Missing modes:** network play is unavailable.

For anything else, [report a bug](../CONTRIBUTING.md#report-a-bug).
