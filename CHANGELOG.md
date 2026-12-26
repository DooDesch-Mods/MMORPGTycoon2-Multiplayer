# Changelog

## 0.1.0-beta.48

This release is for players whose co-op start always ended with "The shared worlds did not match". Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Changed

- All players now use the host's ground heights. The game lets each graphics card work them out, so trees and rocks could stand at slightly different heights on two computers.
- When another mod blocks the shared world, the lobby now says so.
- The report files of a failed start now show which values differ, and name the graphics card and processor.

### Fixed

- The host can leave and go on with the same world as often as they like. Until now the second leave stopped with an error, and the world could no longer be loaded together. Worlds this happened to load again.

### Known issues

- With MT2 Mod Framework 0.9.1 or older, loading some larger worlds together can stop and never finish. Version 0.9.2 fixes this.
- Some larger worlds, for example an older save of Worlds of Titans, need MT2 Mod Framework 0.9.3 or newer in co-op. With an older version the session ends after loading with "The shared worlds did not match".
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 48 and MT2 Mod Framework Runtime 0.8.5 or newer on game build 26719430; 0.9.5 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.47

This release fixes loading a saved co-op world that has a quest giver without a quest. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Fixed

- A saved world with a quest giver that has no quest yet can be loaded together again. The fix in Beta 46 was not enough. Worlds you saved with an earlier version load too.
- An NPC that nothing points at yet can be picked as a quest target.

### Known issues

- With MT2 Mod Framework 0.9.1 or older, loading some larger worlds together can stop and never finish. Version 0.9.2 fixes this.
- Some larger worlds, for example an older save of Worlds of Titans, need MT2 Mod Framework 0.9.3 or newer in co-op. With an older version the session ends after loading with "The shared worlds did not match".
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 47 and MT2 Mod Framework Runtime 0.8.5 or newer on game build 26719430; 0.9.3 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.46

Going on later in a shared new map, roads with bends, and more dungeon editing. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Added

- Roads can have bends: every point you click on the way is shared.
- Dungeon entrances can be moved and removed while the instance count is 0, and undo and redo work for dungeon buildings.

### Fixed

- A saved world could not be loaded together when it had a quest giver but no quest yet. Such a world is accepted now.
- Removing a monster no longer needs a quest to exist somewhere in the world.
- Placing a boss or elite monster was refused when the mouse moved a little during the click.

### Known issues

- With MT2 Mod Framework 0.9.1 or older, loading some larger worlds together can stop and never finish. Version 0.9.2 fixes this.
- Some larger worlds, for example an older save of Worlds of Titans, need MT2 Mod Framework 0.9.3 or newer in co-op. With an older version the session ends after loading with "The shared worlds did not match".
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 46 and MT2 Mod Framework Runtime 0.8.5 or newer on game build 26719430; 0.9.3 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.45

Changes for playing a new map together: roads, NPCs, chat and long sessions. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Changed

- Hiring and firing developers and editing dungeon buildings no longer stop after 64 actions in one session.
- A session now ends only after 4 world repairs within 10 minutes. Before, 3 within 30 minutes ended it.

### Fixed

- Building a road could end the session, because the mod expected a different refund for the road than the game gives.
- Placing an NPC was refused when the mouse moved a little during the click.
- Chat messages written in a running world stayed on "Sending".
- When a player loses the connection, the chat goes on for everybody else.

### Known issues

- With MT2 Mod Framework 0.9.1 or older, loading some larger worlds together can stop and never finish. Version 0.9.2 fixes this.
- Some larger worlds, for example an older save of Worlds of Titans, need MT2 Mod Framework 0.9.3 or newer in co-op. With an older version the session ends after loading with "The shared worlds did not match".
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 45 and MT2 Mod Framework Runtime 0.8.5 or newer on game build 26719430; 0.9.3 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.44

Leaving a running world no longer reloads it for the others, and a third or fourth player can join it. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Changed

- When a friend leaves a running world, the others play on without a reload. This also holds for a host who is left alone.

### Fixed

- A player could not join a world in which two or more others already played. The join stopped with "The new player could not be added to the shared world."
- Some older saves hold a construction job whose building no longer exists. Such a world no longer ends the co-op session after loading.

### Known issues

- With MT2 Mod Framework 0.9.1 or older, loading some larger worlds together can stop and never finish. Version 0.9.2 fixes this.
- Some larger worlds, for example an older save of Worlds of Titans, need MT2 Mod Framework 0.9.3 or newer in co-op. With an older version the session ends after loading with "The shared worlds did not match".
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 44 and MT2 Mod Framework Runtime 0.8.5 or newer on game build 26719430; 0.9.3 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.43

A fix for leaving a running world on a slower computer. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Fixed

- A friend on a slower computer could not leave a running world: the game saved and then stayed on the leaving screen while the others played on.

### Known issues

- Loading some larger worlds together can stop and never finish, for example an older save of Worlds of Titans. Close the game if the loading screen stands still for several minutes. The next version of MT2 Mod Framework fixes this.
- Worlds of Titans still ends the co-op session after loading with "The shared worlds did not match", because a few subscribers stand a few centimeters apart in the two games.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 43 and MT2 Mod Framework Runtime 0.6.7 or newer on game build 26719430; 0.8.0 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.42

A fix for loading older worlds together. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Fixed

- Loading an older world ended the session right after the load when the game removed old parties from it.

### Known issues

- Loading some larger worlds together can stop and never finish, for example an older save of Worlds of Titans. Close the game if the loading screen stands still for several minutes. The next version of MT2 Mod Framework fixes this.
- Worlds of Titans still ends the co-op session after loading with "The shared worlds did not match", because a few subscribers stand a few centimeters apart in the two games.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 42 and MT2 Mod Framework Runtime 0.6.7 or newer on game build 26719430; 0.8.0 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.41

Fixes for lobbies of three and four players and for old saves. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Fixed

- In a lobby of three or four players, someone who joined or left at the wrong moment could leave the others waiting for up to 15 minutes.
- A player who joined at the moment of the start could end the session for everyone.
- One player who never answers no longer throws the other friends out of the lobby.
- A friend who joins while the host saves no longer breaks the reload of the shared world.
- Loading a world that was saved before the game had districts ended the session right after the load.

### New, reports welcome

- All fixes of this version come straight from their automatic tests. Tell me how they do in your session.
- The faster transfer from Beta 40 over a real Steam connection, and the Beta 40 fixes for very large worlds and for three or four players.

### Known issues

- Loading some larger worlds together can stop and never finish, for example an older save of Worlds of Titans. Close the game if the loading screen stands still for several minutes. A fix for MT2 Mod Framework is being tested.
- Worlds of Titans can end the co-op session after loading: the two games load it with small differences. A fix for MT2 Mod Framework is being tested.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 41 and MT2 Mod Framework Runtime 0.6.7 or newer on game build 26719430; 0.8.0 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.40

Faster world transfers, a clear refusal when mods do not match, and a fix for loading very large worlds together. Most tools are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Changed

- Worlds are sent as fast as the connection allows. Before, every transfer was limited to 256 KB/s.
- An interrupted transfer continues where it stopped, and a world your friend already has is not sent again.
- The loading screen shows the size, the speed and the remaining time of a transfer.
- Players whose mods change the game differently can no longer join each other, because their worlds would drift apart. This covers changed game values such as prices and limits and, with Runtime 0.8.0, objects that a mod adds. The refusal says whose mod causes it. Mods that only change pictures, windows or texts may differ.

### Fixed

- Loading a very large world together ended the session with "The connection failed because of invalid data".
- A lobby of three or four players could not start a world.

### New, reports welcome

- The faster transfer over a real Steam connection. The speed was only simulated; continuing a transfer and skipping a known world each worked once with two games on one PC.
- The fix for very large worlds and the fix for three or four players come straight from their automatic tests.

### Known issues

- Loading some larger worlds together can stop and never finish, for example an older save of Worlds of Titans. Close the game if the loading screen stands still for several minutes. A fix for MT2 Mod Framework is being tested.
- Worlds of Titans can end the co-op session after loading: the two games load it with small differences. A fix for MT2 Mod Framework is being tested.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 5.5 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 40 and MT2 Mod Framework Runtime 0.6.7 or newer on game build 26719430; 0.8.0 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.39

A new Steam lobby and the fixes from the first co-op test runs. Most tools from Beta 38 are still new in co-op, so keep a copy of your save and report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Added

- One Multiplayer screen shows where you are: create, join, lobby, loading, playing, leaving or failed. It has player cards, transfer progress and sounds.
- Steam invites and **Join Game** on a friend work at the title screen, start the closed game, and wait for your answer while you play or sit in another lobby.
- The host sees who is ready or still waiting for the world and chooses **Start together**. Picking a saved world no longer starts it.
- A host who started alone can be joined.
- Every refusal and every end of a session has its own text, for example lobby full, other version, Steam offline, host left or connection lost. The ended session has its own card.

### Changed

- When a friend leaves the running world, it reloads and goes on for everyone who stays, also for a host who is left alone. The friend can join again.
- **Cancel** stops a create or join at once.
- Sessions of large worlds start faster.

### Fixed

- One player who never answers no longer ends the session of the others.
- A short Steam reconnect no longer counts as a lost lobby.
- Leaving a session failed when the mod folder had a very long path.
- The autosave window of a friend could stay on "saving.." when the host had saved shortly before.

### Known issues

- Worlds of Titans still ends the co-op session right after loading: the two games load it with small differences.
- A very fast mouse click can get lost in co-op. MT2 Mod Framework Runtime 0.7.3 fixes this.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Steam invites, starting the game from an invite, and sessions with three or four players are new. Reports with real Steam accounts help most.
- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 39 and MT2 Mod Framework Runtime 0.6.7 or newer on game build 26719430; 0.7.3 is recommended. Close the game, update both mods in Vortex and deploy before starting through Steam.

## 0.1.0-beta.38

The code for the whole Multiplayer is written with this release: every tool that was blocked or changed only your own game is now shared. **Most of it is brand new.** Expect bugs, keep a copy of your save, and please report what goes wrong at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

### Added

- Bridges, flight points, teleporters and vehicles with their routes.
- Releases: title and notes, release kind, and launching a release.
- Modular buildings, moving and removing whole groups, and switching a building on or off.
- Painting, editing, renaming and deleting districts; a region's landscape type; monster zone edits.
- Dungeon editing: layout, floors, doors, keys, treasure, monsters, gizmos, lighting, sound, colours and names.
- Characters: create, copy, delete and import a type, health, mana, rage and speed, costume parts, poses and colours, abilities, bosses and boss phases.
- GM powers: heal, kill, warn, ban and respawn actors, and take control of a character.
- Management: statistics points, buying a statistic, game features such as parties and PvP, fixing a bug, the bug fixing policy, and characters in a building service.
- The Multiplayer window shows "Your last action was not applied" for 15 seconds when the session refuses one of your actions.

### Changed

- An action that cannot be applied no longer ends the co-op session. Every game skips it. If only one game could not apply it, the host reloads the shared state and the session goes on, up to 3 times within 30 minutes.

### Known issues

- Worlds of Titans still ends the co-op session right after loading: the two games load it with small differences.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Joining from the lobby list or from a Steam invite, and leaving during a join, were checked with local test games only, not with two Steam accounts.
- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 38 and MT2 Mod Framework Runtime 0.6.7 on game build 26719430. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was built and its automatic tests passed. It was not started in the game before publishing.

## 0.1.0-beta.37

### Fixed

- A co-op session now starts with worlds whose quests lead into a dungeon, to a scenery building such as a festive tent, or into another region. Until now the session start failed on every player's game.

### Changed

- Co-op sessions run faster: the game checks that both worlds match once per tick and reuses that check. With MT2 Mod Framework Runtime 0.6.6 a two-player session on the test PC ran about 3 times as many ticks per second as Early Beta 36 (13 to 39).

### Known issues

- Worlds of Titans still ends the co-op session right after loading: the two games load it with small differences. A fix is planned for Early Beta 38.
- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Joining from the lobby list or from a Steam invite, and leaving during a join, were checked with local test games only, not with two Steam accounts.
- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 37 and MT2 Mod Framework Runtime 0.6.5 or later on game build 26719430; Runtime 0.6.6 is faster. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked with two local game instances on one PC and Runtime 0.6.6: a co-op session through the lobby, each player's cursor marker seen by the other, equal world fingerprints during play, and one forced drift that the host repaired before the session went on with equal fingerprints. With Runtime 0.6.4 the Multiplayer menu opened locked and named Runtime 0.6.5. Separate-account online play was not retested for this release.

## 0.1.0-beta.36

### Fixed

- Each autosave period now writes one save. Until now the host and the client could each start one, so a period wrote two saves.
- Loading a world no longer writes a calendar error to the log.
- A co-op session now starts with a save in which a Subscriber is logged in inside a dungeon. This needs MT2 Mod Framework Runtime 0.6.5.
- A client can now join a world with a building inside a dungeon instance. Until now the client's load failed.
- Large worlds with dungeon buildings no longer hang for minutes while the co-op session loads.

### Changed

- When the two games drift apart in a co-op session, the host now reloads its own state of that step on every game and the session goes on. Up to 3 repairs within 30 minutes; the next drift ends the session.
- Before each repair a report naming the step and the differing parts is written to the `diagnostics` folder.
- With a too old MT2 Mod Framework Runtime the Multiplayer menu still opens, names the Runtime version it needs and shows Host, Find a game and Join dimmed and off.

### Known issues

- In a co-op session the autosave comes later than its setting when the game runs below 64 frames per second, for example after about 20 minutes at the 5 minute setting.
- Joining from the lobby list or from a Steam invite, and leaving during a join, were checked with local test games only, not with two Steam accounts.
- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 36 and MT2 Mod Framework Runtime 0.6.5 on game build 26719430. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked with two local game instances on one PC: a co-op session through the lobby, each player's cursor marker seen by the other, equal world fingerprints during play, and one forced drift that the host repaired before the session went on with equal fingerprints. With Runtime 0.6.4 the Multiplayer menu opened locked and named Runtime 0.6.5. Separate-account online play was not retested for this release.

## 0.1.0-beta.35

### Fixed

- Zone, quest, NPC, dungeon cell, region and management changes in a co-op session now also apply on the client's game. Until now the client refused them.
- Building tool previews no longer use up object IDs that both games share, also with Build Pool and while a shared game step runs.
- Opening a lobby and joining it work with the new lobby handling.
- Leave game and joining again work several times in a row.
- Starting a co-op session no longer writes a cursor warning to the log.

### Changed

- Starting the game from a Steam invite while it is closed now waits until the game has loaded and joins at the title screen. The invite expires after 5 minutes.
- Leave game works while a join is still being set up. Until now it was refused.
- Co-op connections use Steam's newer messaging. This version and older ones cannot reach each other: the join ends after 20 seconds, so both players need to update.
- When the two games give out different object IDs, the session now ends at that step and the message names it. Until now the log only reported it.

### Known issues

- Joining from the lobby list or from a Steam invite, and leaving during a join, were checked with local test games only, not with two Steam accounts.
- Applying an ability change in the Character Type Editor and equipping a weapon on a player character were not tested in co-op for this release.
- Bug births were not tested in co-op for this release, because the test world had no released Bugs.
- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 35 and MT2 Mod Framework Runtime 0.6.4 on game build 26719430. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked with two local game instances on one PC: a co-op session through the new lobby, every building tool preview on host and client without object ID differences, and each player's cursor marker seen by the other. A player left and rejoined twice with the world fingerprint equal each time, and a session stayed alive through 9 saves during play. Separate-account online play was not retested for this release.

## 0.1.0-beta.34

### Fixed

- Co-op sessions no longer end at an autosave. Until now the session failed at the first or second autosave, after about 12 or 25 minutes of play.
- The other player's cursor marker shows again. It was missing in 0.1.0-beta.33.
- Random game events draw in the same order on every player's game, and most building tool previews no longer use up object IDs that both games share. This needs Framework Runtime 0.6.4.

### Changed

- After every shared game step both games compare a fingerprint of the world. If the worlds drift apart, the session ends at that step and the message names the part of the world that differs.
- Leave game works in every state: while the shared world is still loading and after a failed start.
- When a player joins, both games compare their Multiplayer, Framework and game builds. A different build is refused before any world is shared, and the message names the side that differs.
- A lost connection is noticed within 20 seconds, also during a long save or world load. A silent host ends the client's session; a silent client leaves the host's session.
- When a session fails, every player sees a short message that says what happened and how to report it. The technical cause is in the log.
- Players and the test setup run the same Multiplayer DLL. The test tools stay off in a normal game.
- Requires MT2 Mod Framework Runtime 0.6.4. Update the Runtime before this release; older Runtimes do not load it.

### Known issues

- When the two games give out different object IDs, the log reports it, but the session goes on.
- Applying an ability change in the Character Type Editor and equipping a weapon on a player character were not tested in co-op for this release.
- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 34 and MT2 Mod Framework Runtime 0.6.4 on game build 26719430. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked with two local game instances on one PC: loading a saved world together and picking every building, network, path, scenery and NPC tool, with the world fingerprint compared after each step. A second co-op session ran through three autosaves: the world fingerprint matched at all 13 checks, and each player saw the other's cursor marker. Separate-account online play was not retested for this release.

## 0.1.0-beta.33

### Fixed

- A new co-op world no longer fails with "Ordered peer covered world witness differs from local Host witness" when a player has finished the tutorial. This needs Framework Runtime 0.6.3.
- Changing a service price no longer ends the co-op session.
- Placing an elite monster works in co-op. Placed monsters no longer make the two worlds drift apart.
- A client that leaves no longer freezes the host's session.
- When the host's session fails, every client sees "Session failed" with the cause instead of waiting without a message.
- After a session fails, Leave game is available at once.
- Clicking a tool that co-op does not share yet no longer blocks Leave game and world reload for that player.
- The co-op cursor markers are no longer blocked by a missing Framework permission. Seeing the other player's cursor in game was not checked for this release.

### Changed

- Requires MT2 Mod Framework Runtime 0.6.3. Update the Runtime before this release; older Runtimes do not load it.

### Known issues

- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 33 and MT2 Mod Framework Runtime 0.6.3 on game build 26719430. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked with two local game instances on one PC: lobby, creating a new world (also with a finished-tutorial profile), loading a saved world together, rejoining, leaving, placing a monster and changing a service price. Separate-account online play was not retested for this release.

## 0.1.0-beta.32

### Changed

- Runs on the current game build 26719430. Older game builds no longer load it.
- Requires MT2 Mod Framework Runtime 0.6.2. Update the Runtime before this release; older Runtimes do not load it.

### Known issues

- Very large saved worlds (about 120 MB) need about 4 GB of memory per game. With too little free memory the game can close while loading.

Both players need Early Beta 32 and MT2 Mod Framework Runtime 0.6.2. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked with two local game instances on one PC: lobby, join, world creation, loading a saved world together and both players in game. Separate-account online play was not retested for this release.

## 0.1.0-beta.31

### Changed

- Requires MT2 Mod Framework Runtime 0.6.0. Update the Runtime before this release; older Runtimes do not load it.
- Remove the unused in-game overlay and the development diagnostics from the plugin. Gameplay is unchanged.

Both players need Early Beta 31 and MT2 Mod Framework Runtime 0.6.0. Close the game, update both mods in Vortex and deploy before starting through Steam.

This release was checked for loading in game with Framework Runtime 0.6.0. Two-player sessions were not retested for this release.

## 0.1.0-beta.30

### Added

- Share supported ability edits and keep the other player's open editor intact.
- Share changes to Base XP and the GM Chat Enabled setting.
- Place, move and remove monsters after loading a saved world.

### Improved

- Reduce waits while the game checks for completed tasks with Framework 0.5.7.

Both players need Early Beta 30 and MT2 Mod Framework Runtime 0.5.7. Close the game, update both mods in Vortex and deploy before starting through Steam.

Acceptance covers selected actions in a small local two-player world. GM Chat Enabled was tested with an empty queue; Check logs and assigned-ticket effects remain untested. Separate-account online play, large worlds and four players still need acceptance testing.

## 0.1.0-beta.29

### Added

- Create, rename and delete quests together through the original game controls.
- Rename classes from the original Design menu on either player.

### Fixed

- Keep class previews from changing the shared simulation's random state.
- Preserve each player's current editor state while a shared class rename completes.

### Improved

- Reuse origin validation within one complete ordered world-state read. A general FPS improvement has not been measured.

Both players need Early Beta 29 and MT2 Mod Framework Runtime 0.5.6. Close the game, update both mods in Vortex and deploy before starting through Steam.

Acceptance covers the listed actions in a small local two-peer world. Quest title execution passed; the Quest captures do not show the title text. Separate-account online play and other unfinished gameplay paths still need acceptance testing.

## 0.1.0-beta.28

### Added

- Share NPC name and online-status changes from either player through the original game controls.

### Improved

- Reduce duplicate origin validation during complete world-state reads. A general FPS improvement has not been measured.

Both players need Early Beta 28 and MT2 Mod Framework Runtime 0.5.5. Close the game, update both mods in Vortex and deploy before starting through Steam.

See the [Beta 27 release notes](https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/releases/tag/v0.1.0-beta.27) for the preceding shared management and save fixes.

## 0.1.0-beta.23

### Fixed

- Reduce repeated checks and unnecessary object-register copies during shared-world updates.
- Fix assigning developers to queued projects in the shared world.
- Avoid loading a newly created Host world twice during session startup.
- Wait for an active Client save before applying the next shared-world update.

### Known issues

Low FPS, long pauses and desyncs can still occur. This update does not resolve every reported performance issue.

Both players need Early Beta 23. Close both games, update in Vortex and deploy before starting through Steam.

## 0.1.0-beta.22

### Fixed

- Start shared-world loading and saving in normal Vortex installations.
- Let Leave lobby cancel a queued world operation or finish leaving after an active operation completes.
- Show Leaving session while exiting after a connection failure.
- Show other players' Steam names in chat.
- Add the chat input binding for Enter to send through the Framework's native UI.

Both players need Early Beta 22. Close both games, update in Vortex and deploy before starting through Steam.

## 0.1.0-beta.21

### Fixed

- Show the loaded Multiplayer version in the lobby and browser.
- Keep the Lobby ID visible while the Host chooses a world.
- Include the Steam invite and public lobby fixes from Beta 20.

Both players need Early Beta 21 and MT2 Mod Framework Runtime 0.2.6 or newer. Close both games, install and enable Beta 21 in Vortex, then deploy before starting through Steam. Gameplay features are unchanged from Beta 19.

## 0.1.0-beta.20

### Fixed

- Keep the lobby open for invites, public search and Lobby ID joins until world preparation starts.
- Receive Steam lobby invites as soon as Multiplayer is ready, before opening a lobby menu.
- Fix Steam invite callbacks on Windows so an accepted invite reaches the normal lobby join flow.
- Show the Lobby ID before loading a world.
- Search public lobbies worldwide.
- Include the correct version and manual installation steps in the packaged README.

Both players need Early Beta 20 and MT2 Mod Framework Runtime 0.2.6 or newer. Close both games before updating. Gameplay features are unchanged from Beta 19.

## 0.1.0-beta.19

### Fixed

- Let developers start modular construction and share the current construction state with the joining player.
- Keep modular buildings available as destinations for NPC quests on both players.
- Continue placing scenery after leaving and rejoining without closing the game.
- Keep NPC edits in modular worlds from ending the co-op session.

### Early Beta

Dungeon, character-design and MMO-management tools remain included as experimental. Some actions can still fail or desync. Full simulation, reconnecting after a game restart, four-player sessions and larger worlds remain unconfirmed.

Both players need Early Beta 19 and MT2 Mod Framework Runtime 0.2.6 or newer. Close the game before updating and keep save backups.

## 0.1.0-beta.18

### Added

- Build with modular prefabs, add or remove blocks and entrances, and undo or redo shared layout edits.
- Save a modular world, load it together and keep editing your buildings.

### Experimental

- Try Dungeon portals, layout tools, doors, keys, treasure and lighting together.
- Create and copy character types, change costumes, edit abilities and import character PNG cards.
- Try server networks, game fees, loans, advertising, staff commands and MMO updates.
- Try the integrated terrain, region, NPC and monster tools, running construction and right-click block removal.

### Known issues

- Experimental features are included, but some interactions can fail or desync. Start with two players in a small world and keep save backups.
- Shared edits can take several seconds or longer. Full simulation, four-player play, larger worlds and performance under load remain incomplete.

### Requirements

Both players need Early Beta 18 and MT2 Mod Framework Runtime 0.2.6. Close the game before updating.


## 0.1.0-beta.17

### Added

- Copy supported buildings and scenery together.
- Group scenery, copy a group and ungroup the original or its copy.
- Clear individual scenery with one click of the game's eraser and share the refund.
- Undo and redo shared building and scenery edits.

### Fixed

- Fix a failed return to the main menu caused by Multiplayer save data.
- Keep both players in sync when copying a building after placement and undo/redo.
- Restore scenery correctly when undoing a building placement that cleared it.
- Keep group names and selection consistent when ungrouping scenery.

### Known issues

- Shared edits can take several seconds or longer to finish.
- The game can occasionally crash during startup.
- This is an Early Beta for two players in small worlds. Gameplay support is still incomplete. Keep backups of your saves.

### Requirements

Both players need Multiplayer Early Beta 17 and MT2 Mod Framework Runtime 0.2.5. Close the game before updating.

## 0.1.0-beta.16

### Added

- Create quests together and edit their titles, required counts and rewards.
- Choose buildings and NPCs as shared quest destinations.

### Fixed

- Fixed path redo being blocked by an incorrect money check.
- Reduce stutters while hosting a shared world.
- Keep building moves and refunds in sync between players.
- Let joining players change the shared game speed and pause.
- Leave a lobby and start another without restarting the game.

## 0.1.0-beta.15

### Added

- Place, move and remove individual Elite monsters together while the world is paused, using the game's original tools.

### Fixed

- Keep monster selection and the active tool consistent after a shared edit.

## 0.1.0-beta.14

### Added

- Open Multiplayer from its own game-desktop icon or the central Mods window.
- Send problem reports privately from the Multiplayer window and keep the confirmed report number for support. Automatic technical reports are optional and off by default.

### Changed

- Multiplayer menus and problem reporting now use English.
- Multiplayer runs as a native MT2 Mod Framework plugin. Install Runtime 0.2.0 separately through Vortex.
- New World opens the original game wizard while connected players wait for the Host.
- The native menu has aligned icons, player portraits and button labels, with visible creating and loading states.

### Early Beta

- In active development. Expect bugs, desyncs and unfinished features. Start with a small world and keep backups. Both players need matching Multiplayer and dependency versions.
