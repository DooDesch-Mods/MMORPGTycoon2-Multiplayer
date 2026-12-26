# MMORPG Tycoon 2 Multiplayer {{MULTIPLAYER_VERSION}}

Build one MMO world together over Steam. Early beta.

> 🛟 **Need help or found a bug?** Get support at [support.doodesch.de/multiplayer](https://support.doodesch.de/multiplayer).

What works in co-op, what needs testing and what is not shared yet: https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer#what-works-in-co-op

Needs MMORPG Tycoon 2 game build 26719430 on Steam (Windows x64), Vortex 2.8.2 or later and MT2 Mod Framework Runtime {{FRAMEWORK_MIN_VERSION}} or newer. Both players need Multiplayer {{MULTIPLAYER_VERSION}} and the same Runtime version.

## Install with Vortex

1. Install the **MMORPG Tycoon 2 Vortex Extension** (https://www.nexusmods.com/site/mods/2465) and restart Vortex.
2. Install the **Framework Runtime** `MT2Framework-<version>-windows-x64.zip` from https://www.nexusmods.com/mmorpgtycoon2/mods/25 (not the SDK ZIP).
3. Install this Multiplayer ZIP, enable it and deploy.
4. Start the game through Steam.

If mods show 'Symbolic links are not allowed', move the Vortex Mod Staging Folder to the game's drive and set Deployment Method to Hardlink Deployment. Details: https://github.com/DooDesch-Mods/MMORPGTycoon2-Vortex#symbolic-links-are-not-allowed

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

## Report a problem

Report in game first: open **Report a problem** in the Multiplayer window, add a short description and choose **Send report privately**. Keep the report number and include it when you contact support. Open a GitHub issue (https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/issues) only when the game does not start or the report cannot be sent.

## Update or remove

Close the game, then update, disable or remove Multiplayer in Vortex and deploy. Your saves and profile data stay. Remove an older standalone Multiplayer loader or Steam proxy before you switch to this plugin. Do not overwrite an unknown WSOCK32.dll or Steam DLL.

## Manual installation

This ZIP is a Framework mod folder. Extracting it beside MT2.exe does not install or enable Multiplayer.

1. Close the game and install the separate Framework Runtime using its manual installation instructions.
2. Read `mt2fw.json` beside MT2.exe. It must enable the Framework and select an absolute profile path. If this file is missing, complete Framework setup first; the loader otherwise starts the original game without mods.
3. Create the `mods/doodesch.multiplayer` folder inside that profile and extract this entire ZIP there.
4. Confirm that `<profile>/mods/doodesch.multiplayer/mod.json` and `MT2MultiplayerPlugin.dll` are beside each other, with the assets folder beside them.
5. Start the game through Steam and open Multiplayer.

Preserve an existing Framework configuration and profile. Do not mix Vortex deployment with manual updates to the same mod folder.

The Framework stores game data, including saves, in `<profile>/game-data`. This profile is separate from the original Steam game data, so existing Steam saves may not appear there. The originals stay untouched. Keep the profile and its game-data folder when you update the mod.

## Package contents

The archive contains no game files, Steam DLL, Framework Runtime, Profiler, sidecar, Python or legacy UI files. The Multiplayer license and third-party notices are included. MT2 Mod Framework and MMORPG Tycoon 2 keep their respective licenses and rights.
