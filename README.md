# MMORPG Tycoon 2 Multiplayer

![MT2 Multiplayer - build your world together. Early beta.](docs/images/multiplayer-cover.png)

Build one MMO world together over Steam.

> 🛟 **Need help or found a bug?** Get support at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

[![Discord](https://mods.doodesch.de/img/badge.svg)](https://mods.doodesch.de)

[Download on Nexus Mods](https://www.nexusmods.com/mmorpgtycoon2/mods/28) | [GitHub releases](https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/releases) | [Changelog](CHANGELOG.md)

## Status

<!-- status:summary:begin -->
**Early beta: 16% proven in co-op, 62% built.** Proven means two players saw it work in game; Needs retest and Partly works count half. Built means the mod shares it, seen working or not.

Multiplayer 0.1.0-beta.34 | game build 26719430 | Framework Runtime 0.6.4 | [Release notes](https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/releases/tag/v0.1.0-beta.34)

![Co-op status of Multiplayer 0.1.0-beta.34: 16% proven in co-op, 62% built, with one bar per area.](docs/images/coop-status.png)

| Status | Features | Meaning |
|---|---:|---|
| 🟩 Works | 15 | Checked in game with two players on the current game build. |
| 🟦 Needs retest | 5 | Worked with two players in an earlier beta; not checked since the game update. |
| 🟨 Partly works | 12 | Some parts checked; others limited or unchecked (the note says which). |
| 🟧 Untested | 60 | The mod shares it, but nobody has seen it work in game yet. |
| 🟥 Not in co-op yet | 39 | The mod does not share it. |
| ⚠️ Known bug | 3 | Meant to be shared, but fails. |
| ⬜ Unknown | 14 | Not known yet. |

## What works in co-op

### 🟩 Works

Checked in game with two players on the current game build.

- **Open the Multiplayer window** - Opens from the desktop icon or Mods... > Multiplayer > Open.
- **Load a saved world together** - Loading a saved world together works, also by clicking its row.
- **Create a new world together** - Creating a new world together works, also with a finished tutorial.
- **Receive the Host's world** - Small worlds arrive and load on the friend's PC.
- **Start together with matching worlds** - Both games check that they have the same world before play starts.
- **Join a game that is already running** - Works: the host reloads the shared world for the friend who joins.
- **A friend leaves mid-game** - The host saves and returns to the title. The session ends.
- **See other players' cursors** - Each player sees the other player's cursor with their name.
- **Paint terrain styles** - Painting terrain works. You need to own the region first.
- **Paint a monster zone** - Painting a monster zone works.
- **Use own or synced service price** - Worked for the Inn.
- **Start an advertising campaign** - Starting one campaign works.
- **Allocate funds to a release** - Changing release funds works.
- **Hire and fire Game Masters** - Hiring and firing Game Masters works.
- **Choose the next release type** - Choosing the release type works.

### 🟦 Needs retest

Worked with two players in an earlier beta; not checked since the game update.

- **Rejoin after a game crash or restart** - Rejoining after restarting the game worked in Beta 25.
- **Move several objects at once** - Moving several objects with undo worked in Beta 26.
- **Group and ungroup objects** - Grouping and ungrouping with undo worked in Beta 26.
- **Rename an NPC and set online status** - Renaming an NPC and setting it online worked in Beta 28.
- **Rename a class** - Renaming a class worked in Beta 29.

### 🟨 Partly works

Some parts checked; others limited or unchecked (the note says which).

- **Host a friends-only lobby** - Hosting works with two games on one PC. Real Steam friends are untried.
- **Join by Lobby ID** - The Join button works on one PC. Typing a Lobby ID over Steam is untried.
- **See who is in the lobby** - The list shows both players. Steam names and avatars are unchecked.
- **Load an older save** - Saves from 2023 versions of the game do not load. Newer saves are unchecked.
- **Save the shared world** - Autosaves run in co-op, three in a row checked. Manual saves are unchecked.
- **Leave the game or lobby** - Leaving a running game works. Leaving a lobby is unchecked.
- **Host leaves or crashes** - A failed host session shows its cause to everyone. A normal host leave is unchecked.
- **Feedback for unsupported actions** - A tool that is not shared yet does nothing and shows no message.
- **Build the server network** - Picking any Network tool keeps the session running. Placing network parts is unchecked.
- **Place, move and remove a monster** - Placing an elite monster works. Moving and removing are unchecked.
- **Set a building's service price** - Changing an Inn price works. Flight and teleporter prices are unchecked.
- **Edit the MMO logo** - Changing the logo text style and applying it works. Other logo parts are unchecked.

## Help us test

Pick an item, try it with a friend and tell us what happened. Use **Report a problem** in the Multiplayer window, then post the report number in the [Discord](https://mods.doodesch.de) with your Multiplayer version, Runtime version and game build.

**Most needed**

- **Host a friends-only lobby** (Partly works) - Hosting works with two games on one PC. Real Steam friends are untried.
- **Join by Lobby ID** (Partly works) - The Join button works on one PC. Typing a Lobby ID over Steam is untried.
- **Join through a Steam invite** (Untested) - Not yet tried with two Steam accounts. Refused while you are already in a lobby.
- **Invite friends** (Untested) - Needs the Steam overlay. The mod cannot see whether your friend got the invite.
- **See who is in the lobby** (Partly works) - The list shows both players. Steam names and avatars are unchecked.
- **Matching mod and game version required** (Untested) - Players with another version should be refused. The message they see is unchecked.
- **Play over the internet on separate Steam accounts** (Untested) - Never checked. All tests so far ran two games on one PC.
- **Steam friends list status** (Untested) - Not yet tried in game.
- **Chat with other players** (Untested) - Not yet tried in game.
- **Save the shared world** (Partly works) - Autosaves run in co-op, three in a row checked. Manual saves are unchecked.
- **Leave the game or lobby** (Partly works) - Leaving a running game works. Leaving a lobby is unchecked.

**Next**

- **Host leaves or crashes** (Partly works) - A failed host session shows its cause to everyone. A normal host leave is unchecked.
- **A friend leaves mid-game** (Works) - The host saves and returns to the title. The session ends.
- **Connection lost notice** (Known bug) - If the host closes while you load, Leave game stays disabled.
- **Rejoin after a game crash or restart** (Needs retest) - Rejoining after restarting the game worked in Beta 25.
- **Place a building** (Untested) - Placing an Inn worked in Beta 27. Other building types are unchecked.
- **Move several objects at once** (Needs retest) - Moving several objects with undo worked in Beta 26.
- **Group and ungroup objects** (Needs retest) - Grouping and ungrouping with undo worked in Beta 26.
- **Paint terrain styles** (Works) - Painting terrain works. You need to own the region first.
- **Buy a region** (Untested) - Shared, not yet tried in game. You need it before you can paint terrain.
- **Place, move and remove a monster** (Partly works) - Placing an elite monster works. Moving and removing are unchecked.
- **Rename an NPC and set online status** (Needs retest) - Renaming an NPC and setting it online worked in Beta 28.
- **Rename a class** (Needs retest) - Renaming a class worked in Beta 29.
- **Use own or synced service price** (Works) - Worked for the Inn.
- **Start an advertising campaign** (Works) - Starting one campaign works.
- **Allocate funds to a release** (Works) - Changing release funds works.
- **Hire and fire Game Masters** (Works) - Hiring and firing Game Masters works.
- **Choose the next release type** (Works) - Choosing the release type works.

**Also useful**

- **Report a problem privately** (Untested) - Sends a private report to support.doodesch.de. Not yet tried end to end.
- **Play a large world** (Unknown) - A world of about 120 MB needs about 4 GB of memory per game. Never checked with two players.
- **Pause and game speed** (Untested) - Normal speed was shared in Beta 27. Pause and fast speeds are unchecked.
- **Play the tutorial together** (Untested) - The first steps seemed to work in an informal run. Most of it was never played by two.
- **Draw a road** (Untested) - Simple roads are shared. Not yet tried on the current version.
- **Delete a road** (Untested) - Shared, not yet tried on the current version.

47 more features are shared but untested, and 14 are not known yet. The [full list](#all-features) has them all.

## Not in co-op yet

> [!WARNING]
> **Avoid in co-op for now: can block leaving the session (found in code, not seen in game).** These features are listed only here.
>
> - **Buildings:** Switch a building on or off
> - **Modular buildings:** Place a modular building; Add or remove modular blocks; Add or remove modular entrances; Right-click block removal
> - **Scenery and groups:** Move or remove a whole group
> - **Terrain, roads and districts:** Paint, erase or delete a district; Edit district look and move its title; Rename a district
> - **Monsters and NPCs:** Edit, reset, respawn or delete a monster zone; Place a boss
> - **Character design:** Create, copy or delete a character type; Import a character PNG card; Create, remove, dock or copy an ability; Edit boss phases
> - **Dungeons:** Edit dungeon layout; Paint dungeon floors; Place doors, keys and treasure; Place monsters and bosses in a dungeon; Edit dungeon gizmos; Change dungeon lighting; Choose dungeon sound; Set dungeon colours and options; Rename a dungeon or prop
> - **Business and money:** Edit the MMO logo
> - **Staff and releases:** Fix a bug; Add characters to a building service; Launch a release

### ⚠️ Known bug

- **Connection lost notice** - If the host closes while you load, Leave game stays disabled.
- **Rename a region or change its type** - Changing a region's type ends the session. Renaming is untried.

### 🟥 Not in co-op yet

- **Flight points, teleporters and vehicles** - Not shared: placing them changes only your game.
- **Build a bridge** - Not shared yet.
- **Choose a region's landscape type** - Blocked in co-op: nothing changes.
- **Heal, kill, warn, ban or respawn actors** - Blocked in co-op: nothing changes.
- **Take control of a character** - Blocked in co-op: nothing changes.
- **Change costume parts, poses and colours** - Not shared. Also stops weapon categories from sharing until you return to the title.
- **Set character health, mana, rage and speed** - Blocked in co-op: nothing changes.
- **Toggle game features (parties, PvP)** - Blocked in co-op: nothing changes.
- **Spend statistics points** - Blocked in co-op: the click does nothing. Development projects still raise stats.
- **Buy a statistic directly** - Blocked in co-op: nothing changes.
- **Set the bug fixing policy** - Not shared: it changes only your game.
- **Write release title and notes** - Blocked in co-op: nothing changes.
- **Toggle the release kind button** - Blocked in co-op: nothing changes.
<!-- status:summary:end -->

## Limits

- Checked with two game instances on one PC. Online play on two PCs with separate Steam accounts is untested.
- Four players are untested.
- A world of about 120 MB needs about 4 GB of memory per game. With less free memory the game can close while loading.
- Saves from 2023 versions of the game do not load.
- The host sometimes stalls after **Create**. Restarting the game helps.
- Start with a small world and keep backups of your saves.

## Install

<!-- status:install:begin -->
Needs MMORPG Tycoon 2 game build 26719430 on Steam (Windows x64), Vortex 2.8.2 or later and MT2 Mod Framework Runtime 0.6.4. Every player needs the same Multiplayer and Runtime version.

1. Install the **MMORPG Tycoon 2 Vortex Extension** (https://www.nexusmods.com/site/mods/2465) and restart Vortex.
2. Install the **Framework Runtime** `MT2Framework-<version>-windows-x64.zip` from https://www.nexusmods.com/mmorpgtycoon2/mods/25 (not the SDK ZIP).
3. Install the Multiplayer ZIP from https://www.nexusmods.com/mmorpgtycoon2/mods/28, enable it and deploy.
4. Start the game through Steam.

If mods show 'Symbolic links are not allowed', move the Vortex Mod Staging Folder to the game's drive and set Deployment Method to Hardlink Deployment. [Details in the Vortex Extension README](https://github.com/DooDesch-Mods/MMORPGTycoon2-Vortex#symbolic-links-are-not-allowed).
<!-- status:install:end -->

## Play

1. Open the **Multiplayer** desktop icon, or choose **Mods... > Multiplayer > Open**.
2. Host: choose **Host with friends** and click **Invite friends**, or give your friend the **Lobby ID**.
3. Join: accept the Steam invite, or enter the **Lobby ID** and choose **Join**.
4. The host chooses **Create a new world**, or picks a saved world and chooses **Load together**. Wait until both players are in the world before you build.
5. Choose **Leave game** to end the session.

## Report a problem

Report in game first: open **Report a problem** in the Multiplayer window, add a short description and choose **Send report privately**. Keep the report number and include it when you [contact support](https://support.doodesch.de/multiplayer). Open a [GitHub issue](https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/issues/new?template=bug.yml) only when the game does not start or the report cannot be sent.

Reports stay private for 30 days. They do not include saves, chat, screenshots or Steam account IDs. Keep passwords and personal information out of the description.

## Update or remove

Close the game, then update, disable or remove Multiplayer in Vortex and deploy. Your saves and profile data stay. Remove an older standalone Multiplayer loader or Steam proxy before you switch to this plugin.

## All features

<!-- status:table:begin -->
<details>
<summary>Show all 148 features by area</summary>

### Lobby and joining

17% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Open the Multiplayer window | 🟩 Works | Opens from the desktop icon or Mods... > Multiplayer > Open. | Beta 33, game build 26719430 |
| Host a friends-only lobby | 🟨 Partly works | Hosting works with two games on one PC. Real Steam friends are untried. | Beta 33, game build 26719430 |
| Host a public lobby | 🟧 Untested | Not yet tried in game. | - |
| Find a public game | 🟧 Untested | Shows up to 50 games. The search gives up after 20 seconds. | - |
| Join by Lobby ID | 🟨 Partly works | The Join button works on one PC. Typing a Lobby ID over Steam is untried. | Beta 33, game build 26719430 |
| Join through a Steam invite | 🟧 Untested | Not yet tried with two Steam accounts. Refused while you are already in a lobby. | - |
| Invite friends | 🟧 Untested | Needs the Steam overlay. The mod cannot see whether your friend got the invite. | - |
| See who is in the lobby | 🟨 Partly works | The list shows both players. Steam names and avatars are unchecked. | Beta 33, game build 26719430 |
| Matching mod and game version required | 🟧 Untested | Players with another version should be refused. The message they see is unchecked. | - |
| Full or closed lobby is refused | 🟧 Untested | Not yet tried in game. | - |
| Play with up to four players | 🟧 Untested | Never checked. Some shared actions may only work with two players. | - |
| Play over the internet on separate Steam accounts | 🟧 Untested | Never checked. All tests so far ran two games on one PC. | - |
| Steam friends list status | 🟧 Untested | Not yet tried in game. | - |
| Chat with other players | 🟧 Untested | Not yet tried in game. | - |
| Report a problem privately | 🟧 Untested | Sends a private report to support.doodesch.de. Not yet tried end to end. | - |

### Start, save and leave

61% proven, 86% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Load a saved world together | 🟩 Works | Loading a saved world together works, also by clicking its row. | Beta 33, game build 26719430 |
| Create a new world together | 🟩 Works | Creating a new world together works, also with a finished tutorial. | Beta 33, game build 26719430 |
| Receive the Host's world | 🟩 Works | Small worlds arrive and load on the friend's PC. | Beta 33, game build 26719430 |
| Start together with matching worlds | 🟩 Works | Both games check that they have the same world before play starts. | Beta 33, game build 26719430 |
| Load an older save | 🟨 Partly works | Saves from 2023 versions of the game do not load. Newer saves are unchecked. | Beta 32, game build 26719430 |
| Play a large world | ⬜ Unknown | A world of about 120 MB needs about 4 GB of memory per game. Never checked with two players. | - |
| Join a game that is already running | 🟩 Works | Works: the host reloads the shared world for the friend who joins. | Beta 33, game build 26719430 |
| Save the shared world | 🟨 Partly works | Autosaves run in co-op, three in a row checked. Manual saves are unchecked. | Beta 34, game build 26719430 |
| Leave the game or lobby | 🟨 Partly works | Leaving a running game works. Leaving a lobby is unchecked. | Beta 33, game build 26719430 |
| Host leaves or crashes | 🟨 Partly works | A failed host session shows its cause to everyone. A normal host leave is unchecked. | Beta 32, game build 26719430 |
| A friend leaves mid-game | 🟩 Works | The host saves and returns to the title. The session ends. | Beta 33, game build 26719430 |
| Connection lost notice | ⚠️ Known bug | If the host closes while you load, Leave game stays disabled. | Beta 32, game build 26719430 |
| Rejoin after a game crash or restart | 🟦 Needs retest | Rejoining after restarting the game worked in Beta 25. | Beta 25, game build 24993678 |
| Lobby locked while playing | 🟧 Untested | The lobby should close to new players while you play. Not yet tried. | - |

### Time and shared state

15% proven, 60% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Pause and game speed | 🟧 Untested | Normal speed was shared in Beta 27. Pause and fast speeds are unchecked. | Beta 27, game build 24993678 |
| Same date, cash and finances | 🟧 Untested | Date, cash and subscribers matched on both screens in Beta 27. | Beta 27, game build 24993678 |
| See other players' cursors | 🟩 Works | Each player sees the other player's cursor with their name. | Beta 34, game build 26719430 |
| Subscribers come and go the same for everyone | 🟧 Untested | Subscriber counts matched in Beta 27. Single subscribers were not compared. | Beta 27, game build 24993678 |
| GM tickets and GM activity | ⬜ Unknown | The GM chat setting is shared. GMs working tickets were never compared. | Beta 30, game build 24993678 |
| Campaign notices, buzz and awards | 🟧 Untested | Campaign start was shared in Beta 27. Notices, buzz and awards are unchecked. | Beta 27, game build 24993678 |
| Analytics window | ⬜ Unknown | Each game keeps its own history. Never compared between players. | - |
| Reports, alerts and thoughts | ⬜ Unknown | Each game makes its own alerts. Never compared between players. | - |
| Parties, toon thoughts and weapon visuals | ⬜ Unknown | Each game shows its own parties and thoughts. Never compared. | - |
| Feedback for unsupported actions | 🟨 Partly works | A tool that is not shared yet does nothing and shows no message. | Beta 32, game build 26719430 |

### Tutorial

0% proven, 63% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Play the tutorial together | 🟧 Untested | The first steps seemed to work in an informal run. Most of it was never played by two. | Beta 32, game build 26719430 |
| Close tutorial welcome windows | 🟧 Untested | Closing a window with X closes it only for you. | - |
| Tutorial unlocks and scripted steps | 🟧 Untested | Each game runs the steps on its own. Not tried past the first steps. | - |
| Tutorial starting point project and staff | 🟧 Untested | Starting project and staff were never checked on the current version. | - |
| Tutorial bridge research | ⬜ Unknown | Not known yet whether bridge research works in co-op. | - |
| Level-two tutorial | 🟧 Untested | Not yet tried. Old 2023 tutorial saves do not load. | - |
| Intro cutscene | ⬜ Unknown | Each game plays its own cutscene. Not checked. | - |
| Streamer and VIP events | ⬜ Unknown | Not known yet whether both players see the same events. | - |

### Buildings

6% proven, 75% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Place a building | 🟧 Untested | Placing an Inn worked in Beta 27. Other building types are unchecked. | Beta 27, game build 24993678 |
| Move a building | 🟧 Untested | Shared, not yet tried in game. | - |
| Remove a building or object | 🟧 Untested | Shared, not yet tried in game. | - |
| Switch a building on or off | 🟥 Not in co-op yet, ⛔ avoid for now | Blocked in co-op: the building keeps its state. | - |
| Flight points, teleporters and vehicles | 🟥 Not in co-op yet | Not shared: placing them changes only your game. | - |
| Move several objects at once | 🟦 Needs retest | Moving several objects with undo worked in Beta 26. | Beta 26, game build 24993678 |
| Copy buildings and scenery | 🟧 Untested | Copying buildings worked in Beta 26. Copying scenery is unchecked. | Beta 26, game build 24993678 |
| Undo and redo edits | 🟧 Untested | Undo worked for moves, copies and groups in Beta 26. Other edits are unchecked. | Beta 26, game build 24993678 |

### Modular buildings

0% proven, 14% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Place a modular building | 🟥 Not in co-op yet, ⛔ avoid for now | Blocked in co-op. Picking the Modular tool can still desync the session. | Beta 32, game build 26719430 |
| Add or remove modular blocks | 🟥 Not in co-op yet, ⛔ avoid for now | Blocked in co-op: nothing changes. | - |
| Add or remove modular entrances | 🟥 Not in co-op yet, ⛔ avoid for now | Blocked in co-op: nothing changes. | - |
| Developers build modular buildings | ⬜ Unknown | Not known yet whether developers build them the same for both players. | - |
| Right-click block removal | 🟥 Not in co-op yet, ⛔ avoid for now | Blocked in co-op: nothing changes. | - |
| Change a modular building's theme | ⬜ Unknown | Not known yet. It may change only your own game. | - |
| Save and reload a modular world | 🟧 Untested | Loading a world with modular buildings is untried. Editing them is blocked. | - |

### Scenery and groups

7% proven, 86% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Place scenery | 🟧 Untested | Shared, not yet tried in game. | - |
| Move or remove one scenery piece | 🟧 Untested | Moving with multi-select worked in Beta 26. Single moves are untried. | - |
| Erase scenery with one click | 🟧 Untested | Shared, not yet tried in game. | - |
| Paint scenery with a brush | 🟧 Untested | Shared, not yet tried in game. | - |
| Erase scenery with a brush | 🟧 Untested | Shared, not yet tried in game. | - |
| Group and ungroup objects | 🟦 Needs retest | Grouping and ungrouping with undo worked in Beta 26. | Beta 26, game build 24993678 |
| Move or remove a whole group | ⚠️ Known bug, ⛔ avoid for now | Fails in co-op: the group stays where it is. | - |

### Terrain, roads and districts

14% proven, 64% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Paint terrain styles | 🟩 Works | Painting terrain works. You need to own the region first. | Beta 33, game build 26719430 |
| Raise or lower the ground | 🟧 Untested | Shared, not yet tried in game. | - |
| Draw a road | 🟧 Untested | Simple roads are shared. Not yet tried on the current version. | - |
| Delete a road | 🟧 Untested | Shared, not yet tried on the current version. | - |
| Build walls and passes | 🟧 Untested | Shared, not yet tried in game. | - |
| Remove walls and passes | 🟧 Untested | Shared, not yet tried in game. | - |
| Build a bridge | 🟥 Not in co-op yet | Not shared yet. | - |
| Paint, erase or delete a district | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Edit district look and move its title | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Rename a district | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Build the server network | 🟨 Partly works | Picking any Network tool keeps the session running. Placing network parts is unchecked. | Beta 34, game build 26719430 |

### Regions

0% proven, 71% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Buy a region | 🟧 Untested | Shared, not yet tried in game. You need it before you can paint terrain. | - |
| Sell a region | 🟧 Untested | Shared, not yet tried in game. Undo of a sale is blocked. | - |
| Choose a region's landscape type | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |
| Set region terrain style slots | 🟧 Untested | Shared, not yet tried in game. | - |
| Set region levels | 🟧 Untested | Shared, not yet tried in game. | - |
| Rename a region or change its type | ⚠️ Known bug | Changing a region's type ends the session. Renaming is untried. | Beta 32, game build 26719430 |
| Change region tint, light, sky and particles | 🟧 Untested | Shared, not yet tried in game. | - |

### Monsters and NPCs

18% proven, 45% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Paint a monster zone | 🟩 Works | Painting a monster zone works. | Beta 32, game build 26719430 |
| Edit, reset, respawn or delete a monster zone | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Place, move and remove a monster | 🟨 Partly works | Placing an elite monster works. Moving and removing are unchecked. | Beta 33, game build 26719430 |
| Place a guard | 🟧 Untested | Shared, not yet tried in game. | - |
| Place a boss | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Monsters fight, roam and respawn | ⬜ Unknown | Not known yet whether fights and respawns stay the same for both. | - |
| Place, move and remove NPCs | 🟧 Untested | Shared, not yet tried on the current version. | - |
| Rename an NPC and set online status | 🟦 Needs retest | Renaming an NPC and setting it online worked in Beta 28. | Beta 28, game build 24993678 |
| Other NPC settings | ⬜ Unknown | Not known yet. | - |
| Heal, kill, warn, ban or respawn actors | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |
| Take control of a character | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |

### Quests

0% proven, 80% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Create, rename and delete quests | 🟧 Untested | Worked in Beta 29. Not yet tried on the current version. | Beta 29, game build 24993678 |
| Set quest kill counts and rewards | 🟧 Untested | Shared, not yet tried in game. | - |
| Choose a quest destination | 🟧 Untested | Buildings in the same region are shared. NPC and monster targets are blocked. | - |
| Quests end when their monster is removed | 🟧 Untested | Shared, not yet tried in game. | - |
| Quest progress and completion | ⬜ Unknown | Each game runs quests on its own. Never compared. Quest undo is blocked. | - |

### Character design

5% proven, 36% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Rename a class | 🟦 Needs retest | Renaming a class worked in Beta 29. | Beta 29, game build 24993678 |
| Create, copy or delete a character type | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Import a character PNG card | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Enable weapon categories on a costume | 🟧 Untested | Shared, not yet tried in game. | - |
| Change costume parts, poses and colours | 🟥 Not in co-op yet | Not shared. Also stops weapon categories from sharing until you return to the title. | - |
| Edit an ability's values and effects | 🟧 Untested | Editing values and effects worked in Beta 30. | Beta 30, game build 24993678 |
| Create, remove, dock or copy an ability | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Edit boss phases | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Set character health, mana, rage and speed | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |
| Set XP and respawn rules | 🟧 Untested | Base XP worked in Beta 30. Respawn rules are unchecked. | Beta 30, game build 24993678 |
| Toggle game features (parties, PvP) | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |

### Dungeons

0% proven, 29% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Create a dungeon | 🟧 Untested | Shared, not yet tried. The entrance cannot be moved or removed later. | - |
| Place, move or remove a dungeon portal | 🟧 Untested | Shared while the instance count is 0. Not yet tried in game. | - |
| Move dungeon buildings | 🟧 Untested | Only portals can be moved. Other dungeon buildings stay blocked. | - |
| Set how many dungeon instances run | 🟧 Untested | Shared, not yet tried in game. | - |
| Players run dungeon instances | ⬜ Unknown | Not known yet whether dungeon runs stay the same for both. | - |
| Edit dungeon layout | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Paint dungeon floors | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Place doors, keys and treasure | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Place monsters and bosses in a dungeon | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Edit dungeon gizmos | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Change dungeon lighting | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Choose dungeon sound | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Set dungeon colours and options | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared. The colour picker changes only on your screen. | - |
| Rename a dungeon or prop | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared. This also covers renaming any prop or building. | - |

### Business and money

44% proven, 78% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Set purchase and subscription price | 🟧 Untested | Shared, not yet tried on the current version. | - |
| Set a building's service price | 🟨 Partly works | Changing an Inn price works. Flight and teleporter prices are unchecked. | Beta 33, game build 26719430 |
| Use own or synced service price | 🟩 Works | Worked for the Inn. | Beta 32, game build 26719430 |
| Take or repay a loan | 🟧 Untested | Shared, not yet tried in game. | - |
| Start an advertising campaign | 🟩 Works | Starting one campaign works. | Beta 32, game build 26719430 |
| Allocate funds to a release | 🟩 Works | Changing release funds works. | Beta 32, game build 26719430 |
| Spend statistics points | 🟥 Not in co-op yet | Blocked in co-op: the click does nothing. Development projects still raise stats. | - |
| Buy a statistic directly | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |
| Edit the MMO logo | 🟨 Partly works, ⛔ avoid for now | Changing the logo text style and applying it works. Other logo parts are unchecked. | Beta 32, game build 26719430 |

### Staff and releases

18% proven, 45% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Hire and fire Game Masters | 🟩 Works | Hiring and firing Game Masters works. | Beta 32, game build 26719430 |
| Set GM chat and cheat policies | 🟧 Untested | The GM chat setting worked in Beta 30. The other 13 settings are unchecked. | Beta 30, game build 24993678 |
| Hire and fire developers | 🟧 Untested | Firing worked in Beta 27. Hiring is unchecked. | Beta 27, game build 24993678 |
| Run development projects | 🟧 Untested | Shared, not yet tried in game. | - |
| Fix a bug | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. Developers still fix bugs on their own. | - |
| Set the bug fixing policy | 🟥 Not in co-op yet | Not shared: it changes only your game. | - |
| Add characters to a building service | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |
| Choose the next release type | 🟩 Works | Choosing the release type works. | Beta 32, game build 26719430 |
| Write release title and notes | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |
| Toggle the release kind button | 🟥 Not in co-op yet | Blocked in co-op: nothing changes. | - |
| Launch a release | 🟥 Not in co-op yet, ⛔ avoid for now | Not shared yet. | - |

</details>
<!-- status:table:end -->

## Credits and links

Created by DooDesch. The [Multiplayer license](LICENSE.md) allows source access and personal changes. Public redistribution and modified public releases require permission.

MinHook, nlohmann/json and SDL keep their own licenses; see [Third-party notices](THIRD_PARTY_NOTICES.md). [MT2 Mod Framework](https://github.com/DooDesch-Mods/MMORPGTycoon2-ModFramework) is MIT-licensed. MMORPG Tycoon 2 and its game artwork are by VectorStorm.

The status on this page is generated from [status/coop-status.json](status/coop-status.json). [Build from source](docs/BUILDING.md) covers the plugin, packaging and tests.

[![DooDesch Mods on Discord](https://mods.doodesch.de/img/card.svg)](https://mods.doodesch.de)
