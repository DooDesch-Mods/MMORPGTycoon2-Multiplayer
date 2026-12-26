# MMORPG Tycoon 2 Multiplayer

![MT2 Multiplayer - build your world together. Early beta.](listing/banner.jpg)

Build one MMO world together over Steam. Early beta.

> 🛟 **Need help or found a bug?** Get support at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

**Early beta:** loading, creating and joining a world together works with two players. Every tool of the game is shared, and most of them are new in co-op. Expect bugs and keep a copy of your save.

[![Discord](https://mods.doodesch.de/img/badge.svg)](https://mods.doodesch.de)

**[Install](#install)** | **[What works in co-op](#what-works-in-co-op)** | [Download on Nexus Mods](https://www.nexusmods.com/mmorpgtycoon2/mods/28) | [GitHub releases](https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/releases) | [Changelog](CHANGELOG.md)

## Install

<!-- status:install:begin -->
Needs MMORPG Tycoon 2 game build 26719430 on Steam (Windows x64), Vortex 2.8.2 or later and MT2 Mod Framework Runtime 0.8.5 or newer. Every player needs the same Multiplayer and Runtime version.

1. Install the **MMORPG Tycoon 2 Vortex Extension** (https://www.nexusmods.com/site/mods/2465) and restart Vortex.
2. Install the **Framework Runtime** `MT2Framework-<version>-windows-x64.zip` from https://www.nexusmods.com/mmorpgtycoon2/mods/25 (not the SDK ZIP).
3. Install the Multiplayer ZIP from https://www.nexusmods.com/mmorpgtycoon2/mods/28, enable it and deploy.
4. Start the game through Steam.

If mods show 'Symbolic links are not allowed', move the Vortex Mod Staging Folder to the game's drive and set Deployment Method to Hardlink Deployment. [Details in the Vortex Extension README](https://github.com/DooDesch-Mods/MMORPGTycoon2-Vortex#symbolic-links-are-not-allowed).
<!-- status:install:end -->

## Play

1. Open the **Multiplayer** desktop icon, or choose **Mods... > Multiplayer > Open**.
2. Host: choose **Host for friends** and click **Invite Steam friends**, or give your friend the lobby ID.
3. Join: accept the Steam invite, choose **Join Game** on your friend in the Steam friends list, or enter the lobby ID and choose **Join**. Steam starts the game first when it is closed. Your friend needs the mod installed too.
4. The host picks a saved world and chooses **Start together**, or chooses **Create a new world**. Wait until everyone is in the world before you build.
5. Choose **Leave game** to end the session.

An invite that arrives while you play waits in the Multiplayer window until you answer it.

## Limits

- So far it runs with two game instances on one PC. Reports from two PCs with separate Steam accounts, and from three or four players, help most.
- A world of about 120 MB needs about 5.5 GB of memory per game. With less free memory the game can close while loading.
- Saves from 2023 versions of the game do not load.
- In rare cases the host stalls after **Create**. Restarting the game helps.
- Start with a small world and keep backups of your saves.

## Status

<!-- status:summary:begin -->
**Early beta: 18% proven in co-op, 91% built.** Proven means two players saw it work in game; Needs retest and Partly works count half. Built means the mod shares it, seen working or not.

Multiplayer 0.1.0-beta.48 | game build 26719430 | Framework Runtime 0.8.5 or newer | [Release notes](https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/releases/tag/v0.1.0-beta.48)

![Co-op status of Multiplayer 0.1.0-beta.48: 18% proven in co-op, 91% built, with one bar per area.](docs/images/coop-status.png)

| Status | Features | Meaning |
|---|---:|---|
| 🟩 Works | 16 | Checked in game with two players on the current game build. |
| 🟦 Needs retest | 5 | Worked with two players in an earlier beta, before the game update. |
| 🟨 Partly works | 17 | Some parts work, others are limited or await reports (the note says which). |
| 🟧 Awaiting reports | 96 | The mod shares it. No two players have confirmed it so far. |
| 🟥 Not in co-op yet | 0 | The mod does not share it. |
| ⚠️ Known bug | 0 | Meant to be shared, but fails. |
| ⬜ Unknown | 14 | Not known yet. |

## What works in co-op

### 🟩 Works

Checked in game with two players on the current game build.

- **Open the Multiplayer window** - Opens from the desktop icon or Mods... > Multiplayer > Open.
- **Chat with other players** - Messages arrive in both directions, in the lobby and while you play.
- **Load a saved world together** - Loading a saved world together works, also by clicking its row.
- **Create a new world together** - Creating a new world together works, also with a finished tutorial.
- **Receive the Host's world** - Small worlds arrive and load on the friend's PC.
- **Start together with matching worlds** - Both games check that they have the same world before play starts.
- **Join a game that is already running** - Works: the host reloads the shared world for the friend who joins.
- **A friend leaves mid-game** - The others play on without a reload, also a host who is left alone. The friend can join again.
- **See other players' cursors** - Each player sees the other player's cursor with their name.
- **Paint terrain styles** - Painting terrain works. You need to own the region first.
- **Paint a monster zone** - Painting a monster zone works.
- **Use own or synced service price** - Worked for the Inn.
- **Start an advertising campaign** - Starting one campaign works.
- **Allocate funds to a release** - Changing release funds works.
- **Hire and fire Game Masters** - Hiring and firing Game Masters works.
- **Choose the next release type** - Choosing the release type works.

### 🟦 Needs retest

Worked with two players in an earlier beta, before the game update.

- **Rejoin after a game crash or restart** - Rejoining after restarting the game worked in Beta 25.
- **Move several objects at once** - Moving several objects with undo worked in Beta 26.
- **Group and ungroup objects** - Grouping and ungrouping with undo worked in Beta 26.
- **Rename an NPC and set online status** - Renaming an NPC and setting it online worked in Beta 28.
- **Rename a class** - Renaming a class worked in Beta 29.

### 🟨 Partly works

Some parts work, others are limited or await reports (the note says which).

- **Host a friends-only lobby** - Hosting works with two games on one PC. Real Steam friends are untried.
- **Join by Lobby ID** - The Join button works on one PC. Typing a Lobby ID over Steam is untried.
- **See who is in the lobby** - The list shows both players. Reports wanted: Steam names and avatars.
- **Load an older save** - Saves from 2023 versions of the game do not load. Reports wanted: newer saves.
- **Save the shared world** - Autosaves run in co-op, three in a row checked. Reports wanted: manual saves.
- **Leave the game or lobby** - Leaving a running game works. Reports wanted: leaving a lobby.
- **Host leaves or crashes** - A host crash or failure shows its cause to everyone. Reports wanted: a normal host leave.
- **Connection lost notice** - A lost host is named and leaving works. Reports wanted: leaving while a world loads.
- **Place a building** - Placing an inn matched in both games. Reports wanted: other building types.
- **Paint scenery with a brush** - Painting scenery matched in both games. Reports wanted: larger areas.
- **Draw a road** - Placing a road with a bend matched in both games. Reports wanted: crossings and long roads.
- **Build the server network** - Picking any Network tool keeps the session running. Reports wanted: placing network parts.
- **Buy a region** - Buying one region matched in both games. You need it before you can paint terrain.
- **Place, move and remove a monster** - Placing an elite monster works. Reports wanted: moving and removing.
- **Place, move and remove NPCs** - Placing a guard and a quest giver matched in both games. Reports wanted: moving and removing.
- **Set a building's service price** - Changing an Inn price works. Reports wanted: flight and teleporter prices.
- **Edit the MMO logo** - Changing the logo text style and applying it works. Reports wanted: other logo parts.

## Help us test

Pick an item, try it with a friend and tell us what happened. Use **Report a problem** in the Multiplayer window, then post the report number in the [Discord](https://mods.doodesch.de) with your Multiplayer version, Runtime version and game build.

**Most needed**

- **Host a friends-only lobby** (Partly works) - Hosting works with two games on one PC. Real Steam friends are untried.
- **Join by Lobby ID** (Partly works) - The Join button works on one PC. Typing a Lobby ID over Steam is untried.
- **Join through a Steam invite** (Awaiting reports) - Reports wanted: two Steam accounts. While you play, the invite waits for your answer.
- **Invite friends** (Awaiting reports) - Needs the Steam overlay. The mod cannot see whether your friend got the invite.
- **See who is in the lobby** (Partly works) - The list shows both players. Reports wanted: Steam names and avatars.
- **Matching mod and game version required** (Awaiting reports) - Players with another version should be refused. Reports wanted: the message they see.
- **Play over the internet on separate Steam accounts** (Awaiting reports) - Never checked. All tests so far ran two games on one PC.
- **Steam friends list status** (Awaiting reports) - Built and ready to try.
- **Save the shared world** (Partly works) - Autosaves run in co-op, three in a row checked. Reports wanted: manual saves.
- **Leave the game or lobby** (Partly works) - Leaving a running game works. Reports wanted: leaving a lobby.

**Next**

- **Host leaves or crashes** (Partly works) - A host crash or failure shows its cause to everyone. Reports wanted: a normal host leave.
- **A friend leaves mid-game** (Works) - The others play on without a reload, also a host who is left alone. The friend can join again.
- **Connection lost notice** (Partly works) - A lost host is named and leaving works. Reports wanted: leaving while a world loads.
- **Rejoin after a game crash or restart** (Needs retest) - Rejoining after restarting the game worked in Beta 25.
- **Place a building** (Partly works) - Placing an inn matched in both games. Reports wanted: other building types.
- **Move several objects at once** (Needs retest) - Moving several objects with undo worked in Beta 26.
- **Group and ungroup objects** (Needs retest) - Grouping and ungrouping with undo worked in Beta 26.
- **Paint terrain styles** (Works) - Painting terrain works. You need to own the region first.
- **Buy a region** (Partly works) - Buying one region matched in both games. You need it before you can paint terrain.
- **Place, move and remove a monster** (Partly works) - Placing an elite monster works. Reports wanted: moving and removing.
- **Rename an NPC and set online status** (Needs retest) - Renaming an NPC and setting it online worked in Beta 28.
- **Rename a class** (Needs retest) - Renaming a class worked in Beta 29.
- **Use own or synced service price** (Works) - Worked for the Inn.
- **Start an advertising campaign** (Works) - Starting one campaign works.
- **Allocate funds to a release** (Works) - Changing release funds works.
- **Hire and fire Game Masters** (Works) - Hiring and firing Game Masters works.
- **Choose the next release type** (Works) - Choosing the release type works.

**Also useful**

- **Report a problem privately** (Awaiting reports) - Sends a private report to support.doodesch.de.
- **Play a large world** (Unknown) - A world of about 120 MB needs about 5.5 GB of memory per game. Reports from two players wanted.
- **Pause and game speed** (Awaiting reports) - Normal speed was shared in Beta 27. Reports wanted: pause and fast speeds.
- **Play the tutorial together** (Awaiting reports) - The first steps seemed to work in an informal run. Most of it was never played by two.
- **Draw a road** (Partly works) - Placing a road with a bend matched in both games. Reports wanted: crossings and long roads.
- **Delete a road** (Awaiting reports) - Shared.

87 more features are shared and await reports, and 14 are not known yet. The [full list](#all-features) has them all.
<!-- status:summary:end -->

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

23% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Open the Multiplayer window | 🟩 Works | Opens from the desktop icon or Mods... > Multiplayer > Open. | Beta 33, game build 26719430 |
| Host a friends-only lobby | 🟨 Partly works | Hosting works with two games on one PC. Real Steam friends are untried. | Beta 33, game build 26719430 |
| Host a public lobby | 🟧 Awaiting reports | Built and ready to try. | - |
| Find a public game | 🟧 Awaiting reports | Shows up to 50 games. The search gives up after 20 seconds. | - |
| Join by Lobby ID | 🟨 Partly works | The Join button works on one PC. Typing a Lobby ID over Steam is untried. | Beta 33, game build 26719430 |
| Join through a Steam invite | 🟧 Awaiting reports | Reports wanted: two Steam accounts. While you play, the invite waits for your answer. | - |
| Invite friends | 🟧 Awaiting reports | Needs the Steam overlay. The mod cannot see whether your friend got the invite. | - |
| See who is in the lobby | 🟨 Partly works | The list shows both players. Reports wanted: Steam names and avatars. | Beta 33, game build 26719430 |
| Matching mod and game version required | 🟧 Awaiting reports | Players with another version should be refused. Reports wanted: the message they see. | - |
| Full or closed lobby is refused | 🟧 Awaiting reports | Built and ready to try. | - |
| Play with up to four players | 🟧 Awaiting reports | Never checked. Some shared actions may only work with two players. | - |
| Play over the internet on separate Steam accounts | 🟧 Awaiting reports | Never checked. All tests so far ran two games on one PC. | - |
| Steam friends list status | 🟧 Awaiting reports | Built and ready to try. | - |
| Chat with other players | 🟩 Works | Messages arrive in both directions, in the lobby and while you play. | Beta 43, game build 26719430 |
| Report a problem privately | 🟧 Awaiting reports | Sends a private report to support.doodesch.de. | - |

### Start, save and leave

64% proven, 93% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Load a saved world together | 🟩 Works | Loading a saved world together works, also by clicking its row. | Beta 47, game build 26719430 |
| Create a new world together | 🟩 Works | Creating a new world together works, also with a finished tutorial. | Beta 33, game build 26719430 |
| Receive the Host's world | 🟩 Works | Small worlds arrive and load on the friend's PC. | Beta 33, game build 26719430 |
| Start together with matching worlds | 🟩 Works | Both games check that they have the same world before play starts. | Beta 33, game build 26719430 |
| Load an older save | 🟨 Partly works | Saves from 2023 versions of the game do not load. Reports wanted: newer saves. | Beta 32, game build 26719430 |
| Play a large world | ⬜ Unknown | A world of about 120 MB needs about 5.5 GB of memory per game. Reports from two players wanted. | - |
| Join a game that is already running | 🟩 Works | Works: the host reloads the shared world for the friend who joins. | Beta 33, game build 26719430 |
| Save the shared world | 🟨 Partly works | Autosaves run in co-op, three in a row checked. Reports wanted: manual saves. | Beta 34, game build 26719430 |
| Leave the game or lobby | 🟨 Partly works | Leaving a running game works. Reports wanted: leaving a lobby. | Beta 33, game build 26719430 |
| Host leaves or crashes | 🟨 Partly works | A host crash or failure shows its cause to everyone. Reports wanted: a normal host leave. | Beta 39, game build 26719430 |
| A friend leaves mid-game | 🟩 Works | The others play on without a reload, also a host who is left alone. The friend can join again. | Beta 39, game build 26719430 |
| Connection lost notice | 🟨 Partly works | A lost host is named and leaving works. Reports wanted: leaving while a world loads. | Beta 39, game build 26719430 |
| Rejoin after a game crash or restart | 🟦 Needs retest | Rejoining after restarting the game worked in Beta 25. | Beta 25, game build 24993678 |
| Lobby locked while a world loads | 🟧 Awaiting reports | The lobby takes no new players while a world loads. | - |

### Time and shared state

10% proven, 60% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Pause and game speed | 🟧 Awaiting reports | Normal speed was shared in Beta 27. Reports wanted: pause and fast speeds. | Beta 27, game build 24993678 |
| Same date, cash and finances | 🟧 Awaiting reports | Date, cash and subscribers matched on both screens in Beta 27. | Beta 27, game build 24993678 |
| See other players' cursors | 🟩 Works | Each player sees the other player's cursor with their name. | Beta 34, game build 26719430 |
| Subscribers come and go the same for everyone | 🟧 Awaiting reports | Subscriber counts matched in Beta 27. Single subscribers were not compared. | Beta 27, game build 24993678 |
| GM tickets and GM activity | ⬜ Unknown | The GM chat setting is shared. GMs working tickets were never compared. | Beta 30, game build 24993678 |
| Campaign notices, buzz and awards | 🟧 Awaiting reports | Campaign start was shared in Beta 27. Reports wanted: notices, buzz and awards. | Beta 27, game build 24993678 |
| Analytics window | ⬜ Unknown | Each game keeps its own history. Never compared between players. | - |
| Reports, alerts and thoughts | ⬜ Unknown | Each game makes its own alerts. Never compared between players. | - |
| Parties, toon thoughts and weapon visuals | ⬜ Unknown | Each game shows its own parties and thoughts. Never compared. | - |
| Feedback for unsupported actions | 🟧 Awaiting reports | The Multiplayer window says when your last action was not applied. | Beta 32, game build 26719430 |

### Tutorial

0% proven, 63% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Play the tutorial together | 🟧 Awaiting reports | The first steps seemed to work in an informal run. Most of it was never played by two. | Beta 32, game build 26719430 |
| Close tutorial welcome windows | 🟧 Awaiting reports | Closing a window with X closes it only for you. | - |
| Tutorial unlocks and scripted steps | 🟧 Awaiting reports | Each game runs the steps on its own. Reports wanted: everything after the first steps. | - |
| Tutorial starting point project and staff | 🟧 Awaiting reports | Starting project and staff were never checked on the current version. | - |
| Tutorial bridge research | ⬜ Unknown | Not known yet whether bridge research works in co-op. | - |
| Level-two tutorial | 🟧 Awaiting reports | Old 2023 tutorial saves do not load. | - |
| Intro cutscene | ⬜ Unknown | Each game plays its own cutscene. Reports wanted. | - |
| Streamer and VIP events | ⬜ Unknown | Not known yet whether both players see the same events. | - |

### Buildings

13% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Place a building | 🟨 Partly works | Placing an inn matched in both games. Reports wanted: other building types. | Beta 45, game build 26719430 |
| Move a building | 🟧 Awaiting reports | Shared. | - |
| Remove a building or object | 🟧 Awaiting reports | Shared. | - |
| Switch a building on or off | 🟧 Awaiting reports | Shared. | - |
| Flight points, teleporters and vehicles | 🟧 Awaiting reports | Buildings, routes and vehicles are shared. | - |
| Move several objects at once | 🟦 Needs retest | Moving several objects with undo worked in Beta 26. | Beta 26, game build 24993678 |
| Copy buildings and scenery | 🟧 Awaiting reports | Copying buildings worked in Beta 26. Reports wanted: copying scenery. | Beta 26, game build 24993678 |
| Undo and redo edits | 🟧 Awaiting reports | Undo worked for moves, copies and groups in Beta 26. Reports wanted: other edits. | Beta 26, game build 24993678 |

### Modular buildings

0% proven, 71% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Place a modular building | 🟧 Awaiting reports | Shared. | Beta 32, game build 26719430 |
| Add or remove modular blocks | 🟧 Awaiting reports | Shared. | - |
| Add or remove modular entrances | 🟧 Awaiting reports | Shared. | - |
| Developers build modular buildings | ⬜ Unknown | Not known yet whether developers build them the same for both players. | - |
| Right-click block removal | 🟧 Awaiting reports | Shared. | - |
| Change a modular building's theme | ⬜ Unknown | The game has no window for it on a finished building. | - |
| Save and reload a modular world | 🟧 Awaiting reports | Loading a world with modular buildings is untried. | - |

### Scenery and groups

14% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Place scenery | 🟧 Awaiting reports | Shared. | - |
| Move or remove one scenery piece | 🟧 Awaiting reports | Moving with multi-select worked in Beta 26. Single moves are untried. | - |
| Erase scenery with one click | 🟧 Awaiting reports | Shared. | - |
| Paint scenery with a brush | 🟨 Partly works | Painting scenery matched in both games. Reports wanted: larger areas. | Beta 45, game build 26719430 |
| Erase scenery with a brush | 🟧 Awaiting reports | Shared. | - |
| Group and ungroup objects | 🟦 Needs retest | Grouping and ungrouping with undo worked in Beta 26. | Beta 26, game build 24993678 |
| Move or remove a whole group | 🟧 Awaiting reports | Shared. | - |

### Terrain, roads and districts

18% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Paint terrain styles | 🟩 Works | Painting terrain works. You need to own the region first. | Beta 33, game build 26719430 |
| Raise or lower the ground | 🟧 Awaiting reports | Shared. | - |
| Draw a road | 🟨 Partly works | Placing a road with a bend matched in both games. Reports wanted: crossings and long roads. | Beta 46, game build 26719430 |
| Delete a road | 🟧 Awaiting reports | Shared. | - |
| Build walls and passes | 🟧 Awaiting reports | Shared. | - |
| Remove walls and passes | 🟧 Awaiting reports | Shared. | - |
| Build a bridge | 🟧 Awaiting reports | Shared. | - |
| Paint, erase or delete a district | 🟧 Awaiting reports | Shared. | - |
| Edit district look and move its title | 🟧 Awaiting reports | Shared. | - |
| Rename a district | 🟧 Awaiting reports | Shared. | - |
| Build the server network | 🟨 Partly works | Picking any Network tool keeps the session running. Reports wanted: placing network parts. | Beta 34, game build 26719430 |

### Regions

7% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Buy a region | 🟨 Partly works | Buying one region matched in both games. You need it before you can paint terrain. | Beta 39, game build 26719430 |
| Sell a region | 🟧 Awaiting reports | Shared. Undo of a sale is shared too. | - |
| Choose a region's landscape type | 🟧 Awaiting reports | Shared. | - |
| Set region terrain style slots | 🟧 Awaiting reports | Shared. | - |
| Set region levels | 🟧 Awaiting reports | Shared. | - |
| Rename a region or change its type | 🟧 Awaiting reports | Shared. Beta 37 ended the session on a type change. | Beta 32, game build 26719430 |
| Change region tint, light, sky and particles | 🟧 Awaiting reports | Shared. | - |

### Monsters and NPCs

23% proven, 82% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Paint a monster zone | 🟩 Works | Painting a monster zone works. | Beta 32, game build 26719430 |
| Edit, reset, respawn or delete a monster zone | 🟧 Awaiting reports | Shared. | - |
| Place, move and remove a monster | 🟨 Partly works | Placing an elite monster works. Reports wanted: moving and removing. | Beta 33, game build 26719430 |
| Place a guard | 🟧 Awaiting reports | Shared. | - |
| Place a boss | 🟧 Awaiting reports | Shared. | - |
| Monsters fight, roam and respawn | ⬜ Unknown | Not known yet whether fights and respawns stay the same for both. | - |
| Place, move and remove NPCs | 🟨 Partly works | Placing a guard and a quest giver matched in both games. Reports wanted: moving and removing. | Beta 45, game build 26719430 |
| Rename an NPC and set online status | 🟦 Needs retest | Renaming an NPC and setting it online worked in Beta 28. | Beta 28, game build 24993678 |
| Other NPC settings | ⬜ Unknown | Not known yet. | - |
| Heal, kill, warn, ban or respawn actors | 🟧 Awaiting reports | Shared. | - |
| Take control of a character | 🟧 Awaiting reports | Shared. | - |

### Quests

0% proven, 80% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Create, rename and delete quests | 🟧 Awaiting reports | Worked in Beta 29. | Beta 29, game build 24993678 |
| Set quest kill counts and rewards | 🟧 Awaiting reports | Shared. | - |
| Choose a quest destination | 🟧 Awaiting reports | Buildings in the same region are shared. NPC and monster targets are shared too. | - |
| Quests end when their monster is removed | 🟧 Awaiting reports | Shared. | - |
| Quest progress and completion | ⬜ Unknown | Each game runs quests on its own. Never compared. | - |

### Character design

5% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Rename a class | 🟦 Needs retest | Renaming a class worked in Beta 29. | Beta 29, game build 24993678 |
| Create, copy or delete a character type | 🟧 Awaiting reports | Shared. | - |
| Import a character PNG card | 🟧 Awaiting reports | Shared. | - |
| Enable weapon categories on a costume | 🟧 Awaiting reports | Shared. | - |
| Change costume parts, poses and colours | 🟧 Awaiting reports | Shared. | - |
| Edit an ability's values and effects | 🟧 Awaiting reports | Editing values and effects worked in Beta 30. | Beta 30, game build 24993678 |
| Create, remove, dock or copy an ability | 🟧 Awaiting reports | Shared. | - |
| Edit boss phases | 🟧 Awaiting reports | Shared. | - |
| Set character health, mana, rage and speed | 🟧 Awaiting reports | Shared. | - |
| Set XP and respawn rules | 🟧 Awaiting reports | Base XP worked in Beta 30. Reports wanted: respawn rules. | Beta 30, game build 24993678 |
| Toggle game features (parties, PvP) | 🟧 Awaiting reports | Shared. | - |

### Dungeons

0% proven, 93% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Create a dungeon | 🟧 Awaiting reports | Shared. | - |
| Place, move or remove a dungeon portal | 🟧 Awaiting reports | Placing is shared. Moving and removing need an instance count of 0. | - |
| Move dungeon buildings | 🟧 Awaiting reports | Entrances and portals can be moved and removed while the instance count is 0. | - |
| Set how many dungeon instances run | 🟧 Awaiting reports | Shared. | - |
| Players run dungeon instances | ⬜ Unknown | Not known yet whether dungeon runs stay the same for both. | - |
| Edit dungeon layout | 🟧 Awaiting reports | Shared. | - |
| Paint dungeon floors | 🟧 Awaiting reports | Shared. | - |
| Place doors, keys and treasure | 🟧 Awaiting reports | Shared. | - |
| Place monsters and bosses in a dungeon | 🟧 Awaiting reports | Shared. | - |
| Edit dungeon gizmos | 🟧 Awaiting reports | Shared. | - |
| Change dungeon lighting | 🟧 Awaiting reports | Shared. | - |
| Choose dungeon sound | 🟧 Awaiting reports | Shared. | - |
| Set dungeon colours and options | 🟧 Awaiting reports | Shared. | - |
| Rename a dungeon or prop | 🟧 Awaiting reports | Shared. This also covers renaming any prop or building. | - |

### Business and money

44% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Set purchase and subscription price | 🟧 Awaiting reports | Shared. | - |
| Set a building's service price | 🟨 Partly works | Changing an Inn price works. Reports wanted: flight and teleporter prices. | Beta 33, game build 26719430 |
| Use own or synced service price | 🟩 Works | Worked for the Inn. | Beta 32, game build 26719430 |
| Take or repay a loan | 🟧 Awaiting reports | Shared. | - |
| Start an advertising campaign | 🟩 Works | Starting one campaign works. | Beta 32, game build 26719430 |
| Allocate funds to a release | 🟩 Works | Changing release funds works. | Beta 32, game build 26719430 |
| Spend statistics points | 🟧 Awaiting reports | Shared. | - |
| Buy a statistic directly | 🟧 Awaiting reports | Shared. | - |
| Edit the MMO logo | 🟨 Partly works | Changing the logo text style and applying it works. Reports wanted: other logo parts. | Beta 32, game build 26719430 |

### Staff and releases

18% proven, 100% built.

| Feature | Status | Note | Last two-player check |
|---|---|---|---|
| Hire and fire Game Masters | 🟩 Works | Hiring and firing Game Masters works. | Beta 32, game build 26719430 |
| Set GM chat and cheat policies | 🟧 Awaiting reports | The GM chat setting worked in Beta 30. Reports wanted: the other 13 settings. | Beta 30, game build 24993678 |
| Hire and fire developers | 🟧 Awaiting reports | Firing worked in Beta 27. Reports wanted: hiring. | Beta 27, game build 24993678 |
| Run development projects | 🟧 Awaiting reports | Shared. | - |
| Fix a bug | 🟧 Awaiting reports | Shared. | - |
| Set the bug fixing policy | 🟧 Awaiting reports | Shared. | - |
| Add characters to a building service | 🟧 Awaiting reports | Shared. | - |
| Choose the next release type | 🟩 Works | Choosing the release type works. | Beta 32, game build 26719430 |
| Write release title and notes | 🟧 Awaiting reports | Shared. | - |
| Toggle the release kind button | 🟧 Awaiting reports | Shared. | - |
| Launch a release | 🟧 Awaiting reports | Shared. | - |

</details>
<!-- status:table:end -->

## Credits and links

Created by DooDesch. The [Multiplayer license](LICENSE.md) allows source access and personal changes. Public redistribution and modified public releases require permission.

MinHook, nlohmann/json and SDL keep their own licenses; see [Third-party notices](THIRD_PARTY_NOTICES.md). [MT2 Mod Framework](https://github.com/DooDesch-Mods/MMORPGTycoon2-ModFramework) is MIT-licensed. MMORPG Tycoon 2 and its game artwork are by VectorStorm.

The status on this page is generated from [status/coop-status.json](status/coop-status.json). [Build from source](docs/BUILDING.md) covers the plugin, packaging and tests.

[![DooDesch Mods on Discord](https://mods.doodesch.de/img/card.svg)](https://mods.doodesch.de)
