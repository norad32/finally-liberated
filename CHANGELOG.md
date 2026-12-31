# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.2.2] - 2026-12-31

### Fixed

- The Slasher Gargant fires Gutbuster: Explosion when you select it instead of firing Ball. ([#168](https://github.com/norad32/finally-liberated/issues/168))
- The Interface Panel highlights only the selected Gutbuster round on both the Slasher Gargant and the Great Gargant. ([#169](https://github.com/norad32/finally-liberated/issues/169))
- A missed Gutbuster ball and its smoke trail follow the shot to the edge of the battlefield. ([#173](https://github.com/norad32/finally-liberated/issues/173))
- The Great Gargant's Magnum Kannon and other direct shots fly towards the point of impact at the correct height. ([#186](https://github.com/norad32/finally-liberated/issues/186))
- Holding `Ctrl` and typing `PALADIN` on the Company Screen reveals the Knight Paladin and Wildboyz Mob. Both can enter battle. ([#180](https://github.com/norad32/finally-liberated/issues/180))
- The bottom corner of the Warhound weapon list no longer brightens when you select another weapon slot. ([#172](https://github.com/norad32/finally-liberated/issues/172))
- Quick Battle plays the confirmation click when you finish choosing units, switch weapon slots or units in Optional Weapons, click Done or confirm deployment. Choosing a company commander with `Enter` and declining the package with `Esc` are silent. ([#187](https://github.com/norad32/finally-liberated/issues/187))
- In Detachment mode, the last computer unit is no longer selected at Player Handover or in the autosave. ([#191](https://github.com/norad32/finally-liberated/issues/191))
- Squad members fall before coming to rest when hit, including when entrenched. ([#170](https://github.com/norad32/finally-liberated/issues/170))
- Space Marines moving in formation no longer briefly stand still between steps. ([#171](https://github.com/norad32/finally-liberated/issues/171))
- Only the squad leader shows the skull symbol when squad members pause between steps. ([#198](https://github.com/norad32/finally-liberated/issues/198))
- Bikes use their uphill and downhill animations. A squad that turns to fire can move to the next tile instead of spending movement points in place. ([#131](https://github.com/norad32/finally-liberated/issues/131))
- Computer-controlled Land Speeders finish climbing over an obstacle before moving on, even when out of sight. ([#188](https://github.com/norad32/finally-liberated/issues/188))
- With Watch AI enabled, footsteps and engines stop when a unit finishes moving out of sight. ([#200](https://github.com/norad32/finally-liberated/issues/200))
- Fading selection arrows no longer darken a squad at the edge of the Tactical Map. ([#145](https://github.com/norad32/finally-liberated/issues/145))
- Hold `Ctrl` in battle to type `EYEOFTERROR`, `CLEANSINGFIRE`, `WHITEDWARF` or `HERETIC`. Tap `Ctrl` to fire. ([#181](https://github.com/norad32/finally-liberated/issues/181))

## [0.2.1] - 2026-12-30

### Fixed

- During deployment, a unit that cannot fit into its new formation or use a tile vacated by its detachment takes the first free tile it can use in a deployment area. ([#184](https://github.com/norad32/finally-liberated/issues/184))
- After losing the defence on campaign turn 9, a surviving regiment can attack first and the battle autosave works again. ([#31](https://github.com/norad32/finally-liberated/issues/31))
- Mobile Ork regiments attack when they meet one of your regiments after campaign turn 9. ([#32](https://github.com/norad32/finally-liberated/issues/32))
- After a successful defence, destroyed detachments leave free detachment slots and damaged detachments keep their surviving units. ([#33](https://github.com/norad32/finally-liberated/issues/33))
- Starting a new campaign resets the campaign turn to 0, even after loading a save. ([#42](https://github.com/norad32/finally-liberated/issues/42))
- On the Regiment Screen in a campaign, click an empty company slot or the add-company button to hire a company commander. ([#34](https://github.com/norad32/finally-liberated/issues/34))
- The Company Screen shows the Land Raider Squadron preview, and all three Land Raiders can deploy. ([#167](https://github.com/norad32/finally-liberated/issues/167))
- Pressing `Esc` during Player Handover starts the next player's phase instead of ending the battle. ([#115](https://github.com/norad32/finally-liberated/issues/115))
- Back, Exit and `Esc` close the battle options and show a warning if the options cannot be saved. ([#116](https://github.com/norad32/finally-liberated/issues/116))
- Long comments in `epic.ini` can no longer change options such as `UseGrid`. ([#96](https://github.com/norad32/finally-liberated/issues/96))
- In Quick Battle, the Company Screen or Regiment Screen stays open and explains why an army cannot deploy if it has only strike craft or too few small units to defend in Relief. ([#41](https://github.com/norad32/finally-liberated/issues/41))

## [0.2.0] - 2026-12-29

### Added

- Finally Liberated finds the original game files automatically and keeps saves and options in a separate folder. ([#164](https://github.com/norad32/finally-liberated/issues/164))
- The Arch and Ubuntu packages add Finally Liberated to the Games menu. The launcher, AppImage and game window share a new icon. ([#164](https://github.com/norad32/finally-liberated/issues/164))
- Quick Battle: Flank Attack and Relief, with their extra deployment areas and resource point limits. ([#89](https://github.com/norad32/finally-liberated/issues/89))
- Quick Battle: the computer can play in either player slot, so it can also attack and move first. ([#90](https://github.com/norad32/finally-liberated/issues/90))
- Quick Battle: the computer can play with armies of more than 3,000 resource points. ([#91](https://github.com/norad32/finally-liberated/issues/91))
- Quick Battle: up to four armies on two sides, each played by a human or the computer. Original saves of these battles load too. ([#93](https://github.com/norad32/finally-liberated/issues/93))
- Destruktor Rokkits with a blast around their target. ([#39](https://github.com/norad32/finally-liberated/issues/39))
- The attack of the Weirdboy Tower, powered by Orks nearby. ([#39](https://github.com/norad32/finally-liberated/issues/39))
- Flame weapons that hit every unit in their path. ([#39](https://github.com/norad32/finally-liberated/issues/39))
- The Bubble Chukka creates a Force Bubble. A vehicle inside hits itself with its next shots. ([#39](https://github.com/norad32/finally-liberated/issues/39))

### Changed

- Quick Battle setup says when a human player is missing. ([#92](https://github.com/norad32/finally-liberated/issues/92))
- Loading a save during a battle selects the first unit that can act, as in the original. The unit selected in the save is only kept when loading from the main menu. ([#132](https://github.com/norad32/finally-liberated/issues/132))
- The game says why a save can't be loaded or written, and tells you once if the autosave fails. The terminal shows the details. ([#153](https://github.com/norad32/finally-liberated/issues/153))

### Fixed

- Units in the central Relief area face the same way as the rest of their army. In the original, they can keep their facing from an earlier battle. ([#8](https://github.com/norad32/finally-liberated/issues/8), original)
- The computer goes on with its other units if one of them finds no target. In the original, it can end its whole phase. ([#9](https://github.com/norad32/finally-liberated/issues/9), original)
- The corner map shows an enemy flyer as soon as it is spotted, not only once it moves. ([#10](https://github.com/norad32/finally-liberated/issues/10), original)
- Loading a save removes a flashing target marker of the current battle. ([#11](https://github.com/norad32/finally-liberated/issues/11), original)
- The warning about too many resource points in a deployment area disappears completely. In the original, part of its frame stays on the screen. ([#107](https://github.com/norad32/finally-liberated/issues/107), original)
- Automatic deployment never places units outside their deployment areas, even if there is too little room. ([#108](https://github.com/norad32/finally-liberated/issues/108), original)
- Units still waiting to be placed no longer block tiles. ([#12](https://github.com/norad32/finally-liberated/issues/12))
- Vehicles that cover several tiles and move as a detachment keep their distance from each other. ([#13](https://github.com/norad32/finally-liberated/issues/13))
- Vehicles no longer take a detour when charging an enemy. ([#14](https://github.com/norad32/finally-liberated/issues/14))
- Vehicles can no longer squeeze past every small unit. ([#15](https://github.com/norad32/finally-liberated/issues/15))
- The target marker flashes when a unit picks its own target. ([#16](https://github.com/norad32/finally-liberated/issues/16))
- Clicking a detachment in the detachment roster shows it on the map. ([#17](https://github.com/norad32/finally-liberated/issues/17))
- Deployment buttons keep their highlight. ([#18](https://github.com/norad32/finally-liberated/issues/18))
- Entrenched squads keep their pose while firing. ([#19](https://github.com/norad32/finally-liberated/issues/19))
- Squads no longer shift position before their firing animation starts. ([#20](https://github.com/norad32/finally-liberated/issues/20))
- The view follows computer units that move without an animation. ([#21](https://github.com/norad32/finally-liberated/issues/21))
- Buildings turn see-through and solid again at the right moment. ([#22](https://github.com/norad32/finally-liberated/issues/22))
- Titans see over obstacles and can be seen above them. ([#23](https://github.com/norad32/finally-liberated/issues/23))
- A Warlord's missile launcher fires only once per battle. ([#24](https://github.com/norad32/finally-liberated/issues/24))
- Titans show the firing animation of their third weapon. ([#25](https://github.com/norad32/finally-liberated/issues/25))
- Original saves of large battles with Titans can be loaded. ([#26](https://github.com/norad32/finally-liberated/issues/26))
- A unit dropped by a lifting beam kills the whole squad it lands on. ([#27](https://github.com/norad32/finally-liberated/issues/27))
- Pressing the handle of a slider or scroll bar centres it under the cursor. ([#28](https://github.com/norad32/finally-liberated/issues/28))
- A charge that stops short of its target no longer continues with the next order. ([#109](https://github.com/norad32/finally-liberated/issues/109))
- Original saves load even if a charge failed or a squad was turning when the game was saved. ([#110](https://github.com/norad32/finally-liberated/issues/110))
- Quick Battle: autosave no longer fails while a vehicle is firing. ([#111](https://github.com/norad32/finally-liberated/issues/111))
- "Watch computer moves" no longer plays the moves of units you can't see. ([#98](https://github.com/norad32/finally-liberated/issues/98))
- The game no longer crashes if the last unit to act is destroyed while the result of a battle is shown. ([#99](https://github.com/norad32/finally-liberated/issues/99))
- The next unit is selected after a Kustom Kannon blows up. ([#100](https://github.com/norad32/finally-liberated/issues/100))
- Shield and armour hits are heard when a Pulsa Rokkit pulse throws a unit. ([#101](https://github.com/norad32/finally-liberated/issues/101))
- Gutbuster: Explosion reaches two tiles instead of one. ([#113](https://github.com/norad32/finally-liberated/issues/113))
- The view follows every shot that a Dragster deflects. ([#114](https://github.com/norad32/finally-liberated/issues/114))
- A stutter or an open window no longer changes the result of an attack. ([#117](https://github.com/norad32/finally-liberated/issues/117), original)
- Squads pay only once for each step and no longer get stuck on a charge. ([#118](https://github.com/norad32/finally-liberated/issues/118))
- Squads no longer get stuck when a squad member dies on the move. ([#119](https://github.com/norad32/finally-liberated/issues/119))
- Squads no longer get stuck when their move is undone or they get a new order during their last step. ([#121](https://github.com/norad32/finally-liberated/issues/121))
- The game no longer crashes when a unit charges without a target, for example after a charge that stopped short. ([#120](https://github.com/norad32/finally-liberated/issues/120))
- Undo ends when another unit is selected. Two units can no longer end up on the same tile. ([#35](https://github.com/norad32/finally-liberated/issues/35))
- Undo only goes back to the tile where a hidden enemy came into view. ([#36](https://github.com/norad32/finally-liberated/issues/36))
- Undo takes back every move since the unit was selected, not only the last one. ([#122](https://github.com/norad32/finally-liberated/issues/122))
- War engines stop at once when they lose their drive. ([#38](https://github.com/norad32/finally-liberated/issues/38))
- The Entrench button also ends entrenchment, so the squad can move again. The message bar explains why an entrenched squad cannot move. ([#30](https://github.com/norad32/finally-liberated/issues/30))
- Entrenching counts as an action. In Detachment mode, the player can no longer switch to another detachment afterwards. ([#30](https://github.com/norad32/finally-liberated/issues/30))
- Squads that embark while entrenched are no longer entrenched when they disembark. ([#30](https://github.com/norad32/finally-liberated/issues/30))
- The Entrench button says how many movement points a squad needs if it has too few. ([#123](https://github.com/norad32/finally-liberated/issues/123))
- Units no longer stop behind another one that is still moving. They wait for it, or go around it if it stays. ([#37](https://github.com/norad32/finally-liberated/issues/37))
- Vehicles that move in formation set off together. Each one used to wait until the one before it had arrived. ([#37](https://github.com/norad32/finally-liberated/issues/37))
- The facing dial follows the selected unit while it moves, not only at the end. ([#37](https://github.com/norad32/finally-liberated/issues/37))
- Bike and cavalry squads fire all their shots, and one volley removes only one of their squad members. ([#40](https://github.com/norad32/finally-liberated/issues/40))
- Squads turn towards their target before they fire. ([#127](https://github.com/norad32/finally-liberated/issues/127))
- If the selected unit is destroyed, the game goes on with the right unit of its detachment. ([#128](https://github.com/norad32/finally-liberated/issues/128))
- Destroyed bikes explode and smoke, and the interface panel shows how many squad members a bike squad really has. ([#129](https://github.com/norad32/finally-liberated/issues/129))
- The arrows stay around the selected unit when an enemy answers its shots with Snap Fire. ([#130](https://github.com/norad32/finally-liberated/issues/130))
- Campaigns can be saved on every difficulty and after any order of conquests. ([#29](https://github.com/norad32/finally-liberated/issues/29))
- Clicking a unit moves the map so that its target is visible too. ([#140](https://github.com/norad32/finally-liberated/issues/140))
- After loading, the cursor and the message bar fit the unit below the cursor at once. ([#141](https://github.com/norad32/finally-liberated/issues/141))
- Battles between human players no longer hang if a shot lands while routed units move. ([#142](https://github.com/norad32/finally-liberated/issues/142))
- A unit fires at its target even if an earlier shot at a tile was interrupted. ([#143](https://github.com/norad32/finally-liberated/issues/143))
- Vehicles, bikes and Titans are heard when they fight in Close Combat. ([#94](https://github.com/norad32/finally-liberated/issues/94))
- Land Speeders come down to fight in Close Combat, and fly on to the tile of a squad they beat. ([#149](https://github.com/norad32/finally-liberated/issues/149))
- Units that go out of sight halfway through a step arrive at once and can be hit by Snap Fire. ([#149](https://github.com/norad32/finally-liberated/issues/149))
- Quick Battles can be saved after turn 11. ([#97](https://github.com/norad32/finally-liberated/issues/97))
- Saving over a file with an upper-case name such as `1.DAT` replaces it. ([#95](https://github.com/norad32/finally-liberated/issues/95))
- Battles that the game saved but could not load again now load, including those saved with 0.1.0. ([#151](https://github.com/norad32/finally-liberated/issues/151))
- Battles can be saved at almost any moment between two orders. ([#151](https://github.com/norad32/finally-liberated/issues/151))
- Battles with Land Speeders and Thunderhawks can be saved. ([#150](https://github.com/norad32/finally-liberated/issues/150))
- Quick Battles can be saved after cancelling the list of company commanders, and such saves from 0.1.0 load. ([#157](https://github.com/norad32/finally-liberated/issues/157))
- The autosave is no longer lost while a Pulsa Rokkit pulse spreads. ([#158](https://github.com/norad32/finally-liberated/issues/158))
- A squad no longer stops on a tile where another unit stands. ([#159](https://github.com/norad32/finally-liberated/issues/159))
- Turning a vehicle that Snap Fire stopped between two tiles no longer makes the battle hang. ([#160](https://github.com/norad32/finally-liberated/issues/160))
- Undo takes back a whole move in formation, even if the formation button is off by then. Two units no longer end up on the same tile. ([#155](https://github.com/norad32/finally-liberated/issues/155), original)
- Undo also returns a flyer to its old altitude. ([#156](https://github.com/norad32/finally-liberated/issues/156), original)

## [0.1.0] - 2026-12-25

### Added

- First public release: the campaign, tutorial and Quick Battles for two armies, against the computer or in hotseat mode.
- Loading and saving original save games.
- Packages for Arch Linux and Ubuntu 26.04, and an AppImage.

[unreleased]: https://github.com/norad32/finally-liberated/compare/v0.2.2...HEAD
[0.2.2]: https://github.com/norad32/finally-liberated/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/norad32/finally-liberated/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/norad32/finally-liberated/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/norad32/finally-liberated/releases/tag/v0.1.0
