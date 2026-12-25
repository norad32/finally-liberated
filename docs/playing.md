# Player guide

[Install a package](../README.md#install) or [build the game](building.md) first.
For rules and controls, see [Game modes](game-modes.md),
[Keyboard shortcuts](keyboard-shortcuts.md) and [Unit stats](unit-stats.md).

## Game data

Point the game at your original installation. It must contain `BIN`, `BNK`,
`CEL`, `DAT`, `MPP`, `VIDEO` and the other original files. Upper and lower
case don't matter. You don't need the CD, and `MUSIC` is optional.

The game only reads this folder. You can keep it read-only.

## Command line

```text
finally-liberated DATA_ROOT [OPTIONS_INI [PRIVATE_SAVE_DIR]]
```

| Argument | Purpose | If omitted |
| --- | --- | --- |
| `DATA_ROOT` | Original installation | Required |
| `OPTIONS_INI` | Settings file. It must already exist, but can be empty. | Default settings, and changes are lost on exit |
| `PRIVATE_SAVE_DIR` | Folder for saves. It must exist and can't be a symbolic link. | Saving and loading are unavailable |

`finally-liberated --version` prints the version.

### Launch script

To avoid typing the paths each time, save this as `~/.local/bin/play-liberated`
and set `game` to your installation:

```sh
#!/bin/sh
game="/path/to/Final Liberation"
profile="${XDG_DATA_HOME:-$HOME/.local/share}/finally-liberated"
mkdir -p "$profile/SAV"
touch "$profile/epic.ini"
exec finally-liberated "$game" "$profile/epic.ini" "$profile/SAV"
```

Make it executable with `chmod +x ~/.local/bin/play-liberated`.

## Saves

Saves are numbered files in the original format, such as `1.dat`.
Slot 0 is the autosave.

To continue a game from the Windows version:

1. Copy the file from the original `SAV` folder into your profile's `SAV` folder. Keep the original as a backup.
2. Name it in lower case with an unused number, for example `1.dat`.
3. Press `L` at the main menu and choose the slot.

## Settings

Change settings from the options screen in a campaign or battle. They are
stored in the `[Options]` section of your settings file:

| Key | Default | Setting |
| --- | ---: | --- |
| `MusicVol` | 100 | Music volume, 0–127 |
| `FX_Volume` | 127 | Effects volume, 0–127 |
| `MV_Volume` | 127 | Unit voices and movement sounds, 0–127 |
| `UseGrid` | 0 | Show the grid, 0 or 1 |
| `DoVideo` | 1 | Play movies, 0 or 1 |
| `WatchAI` | 0 | Follow the computer's units, 0 or 1 |
| `AutoSave` | 1 | Save automatically during battles, 0 or 1 |

## Troubleshooting

| Problem | Try this |
| --- | --- |
| The game prints `Usage:` and exits | Pass the path to the original installation. Put quotes around paths with spaces. |
| `Cannot read asset` | Check that `DATA_ROOT` is the folder containing `BIN` and `DAT`, not one of its parents. |
| The AppImage reports a FUSE error | Add `--appimage-extract-and-run` before the other arguments. |
| The AppImage reports a missing `GLIBC` version | Your distribution is older than Ubuntu 26.04. [Build from source](building.md) instead. |
| A launcher reports an error when you quit | Normal exit returns status 1, as in the original game. Status 2 means startup or display failed. |

## Known issues

- **Upper-case save names:** if a slot's file is named `1.DAT`, saving to that slot creates a second file, `1.dat`. Neither can then be loaded. Rename imported saves to lower case.
- **Long lines in the settings file:** a line over 255 characters can be misread as a setting. Keep comments short.
- **Missing modes:** network play, Flank Attack and Relief are unavailable.

For anything else, [report a bug](../CONTRIBUTING.md#report-a-bug).
