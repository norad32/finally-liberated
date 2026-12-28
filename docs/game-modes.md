# Game modes

## Tutorial

Practise with a preset Imperial army against the Orks. Deploy your units,
move them into cover and try ranged fire and Close Combat.

## Campaign

Win the opening battle at Zhukov to reach the Strategic Map. Your goal is
to capture the Ork fortress in Lutov's Wastes. If a mobile regiment guards the
fortress, defeat it first, then attack again to beat the garrison.

### Difficulty

Difficulty sets the Orks' resource points for detachments. When you attack, the game
adds up the value of your surviving units, raises it to the minimum if needed,
then applies the multiplier.

| Difficulty | Minimum | Multiplier | Limit against a 1,000-point regiment |
| --- | ---: | ---: | ---: |
| Easy (default) | 250 | 75% | 750 |
| Normal | 500 | 100% | 1,000 |
| Hard | 750 | 150% | 1,500 |

The minimum doubles at the fortress. Ork counterattacks use the minimum
regardless of your regiment's value. The Orks must stay below the limit
and can only field detachments available in that region.

### Strategic Map

- Each regiment gets one action per campaign turn. Select it and click a neighbouring region to move or attack.
- End the campaign turn to collect resource points from every region you control. All regiments share these resource points.
- Losses carry over. Losing a battle costs you the regiment. Losing your last regiment ends the campaign.

### Reinforcements

Capturing certain regions unlocks new detachments for purchase. These regions
also give you a regiment that can act next campaign turn.

| Region | Income per campaign turn | Examples of new purchases |
| --- | ---: | --- |
| Kotslev | 20 | Leman Russ, Basilisk, Warhound |
| Tollcharin | 10 | Space Marines, Thunderhawk, Land Raider |
| Port Kosygin | 10 | Leviathan, Shadow Sword, Storm Hammer |
| Borodni | 35 | Hydra, Hellhound, Manticore |
| Ryti | 10 | Bombard, Deathstrike, Basilisk |
| Vorkata Reaches | 15 | Warhound, Reaver, Warlord |

To buy a detachment:

1. Select a regiment and click a company at the bottom of the Strategic Map.
2. Choose a detachment from the purchase list. The company commander must accept its type and have a compatible empty detachment slot. Each company holds up to four detachments.
3. Click the purchase button to spend the listed resource points, then choose **Done** to return to the map.

### Repairs and transfer list

- **Repair:** To replace all missing units, click the detachment’s repair icon and confirm the cost. Pay half their combined [base cost](unit-stats.md), rounded down. Replacing one Basilisk costs 17 resource points. Replacing two together costs 35.
- **Transfer:** Right-click a detachment or company and choose **Transfer** to put it on the transfer list for free. Right-click a compatible empty company or detachment slot to assign it. Transfers within the same region are immediate. Other regions must wait until next campaign turn.
- **Remove:** Permanently disband a detachment or company for half its cost. You must leave at least one detachment in the regiment.

## Quick Battle

Fight a standalone battle as the Imperials or Orks. Choose the map, scenario
and direction of attack. Give each army 500 to 8,000 resource points.
Give both armies the same number of resource points for an even battle or give the attacker more.

Choose company commanders, buy detachments and select optional weapons.
Deploy your army and fight for objectives. The closest active unit within
five tiles controls an objective. A tie between sides makes it neutral.
If no units are in range, the last owner keeps control.

| Scenario | Deployment |
| --- | --- |
| Meeting Engagement | Both armies deploy within 15 tiles of opposite map edges. |
| Assault | The attacker deploys within 15 tiles of one edge. The defender has 45 tiles on the opposite side. |
| Flank Attack | The attacker also gets two flank areas beside the defender. Each can hold up to 25% of the army's resource points. |
| Relief | The defender places 15–25% of the army's resource points in the centre of the map and the rest on the edge. |

Play against the computer or take turns on one computer in hot-seat mode.
The computer can take any player slot. Player one attacks and moves first, so give
that player slot to the computer to defend against it. At least one player must be human.
Network play is unavailable.

### Three or four armies

Players one and two always oppose each other. Open player slot three or four to add
an Imperial or Ork army. It joins the side that already has its army type, so you can
play two against two or one against three.

- Players buy and deploy their armies in order. Allies share the same deployment areas.
- Every army takes its own phase, in order. A destroyed army is skipped.
- Each army sees only what its own units see. Allies don't share spotted enemies,
  and their units disappear when none of yours can see them.
- An objective belongs to a side. It reduces each opposing army's morale score by 25 per turn.
- The battle ends when all armies of one side have a morale score of zero. Each human player
  then sees their own losses on the [Casualty Screen](keyboard-shortcuts.md#casualty-screen).

## Play Mode

Campaign and Quick Battle offer two play modes.

| Mode | How phases work |
| --- | --- |
| Whole Regiment | Move and fire with your entire army before the other side acts. |
| Detachment | Alternate after each detachment. Finish its orders before passing play. |

On the player handover screen, the turn announcement shows the incoming army leader's
name and the turn number. Press `Enter` to start the phase.
