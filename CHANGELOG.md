# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Quick Battle: Flank Attack and Relief, with their extra deployment zones and points limits.
- Quick Battle: the computer can play in either slot, so it can also attack and move first.
- Quick Battle: the computer can play with armies of more than 3,000 points.

### Changed

- Quick Battle setup says when a human player is missing or when three or four armies are selected.

### Fixed

- Units still waiting to be placed no longer block tiles.
- Large vehicles moving as a detachment keep their distance from each other.
- Vehicles no longer take a detour when charging an enemy.
- Vehicles can no longer squeeze past every small unit.
- The target marker flashes when a unit picks its own target.
- Clicking a detachment in the deployment list shows it on the map.
- Deployment buttons keep their highlight.
- Squads firing from cover are drawn in cover.
- Squads no longer shift position before their firing animation starts.
- The view follows computer units that move without an animation.
- Buildings turn see-through and solid again at the right moment.
- Titans see over obstacles and can be seen above them.
- A Warlord's missile launcher fires only once per battle.
- Titans show the firing animation of their third weapon.
- Original saves of large battles with Titans can be loaded.
- A unit dropped by a lifting beam kills the whole squad it lands on.
- Pressing the handle of a slider or scroll bar centres it under the pointer.

## [0.1.0] - 2026-12-25

### Added

- First public release: the campaign, tutorial and Quick Battles for two armies, against the computer or in hotseat mode.
- Loading and saving original save games.
- Packages for Arch Linux and Ubuntu 26.04, and an AppImage.

[unreleased]: https://github.com/norad32/finally-liberated/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/norad32/finally-liberated/releases/tag/v0.1.0
