// Copyright Diego Merayo Merayo. All Rights Reserved

#pragma once

// A small playable prototype of the factory game for trying several peers against each other; see Scripts/RunPlaytest.py. It does nothing
// unless the process was started with -DFSimPlay, and does not exist in shipping builds.
//
//   -DFSimPlay            host (on a listen server) or join (after `open <host>`) a factory game and draw it
//   -DFSimPlayers=N       seats the game has (default 4)
//   -DFSimMinPlayers=M    players the host waits for before it starts (default 1: it starts alone, the others join in progress)
//   -DFSimSeed=S          the world's seed
//   -DFSimMods=P,Q        on the host: the game uses the mods with these pack ids (16 hex digits each) besides the base game; the others get them from the host
//   -DFSimTerrain=H       on the host: the game is played on the terrain asset with this hash (16 hex digits, as the bake logs it) instead of the one the seed makes; the
//                         others need that asset too
//   -DFSimHostScreen      on the host: show the screen to choose the mods, the terrain and the seats and host when Host is pressed, instead of hosting at once (-DFSimMods
//                         and -DFSimTerrain are what is chosen to begin with)
//   -DFSimBot             this peer plays by itself, building and taking down buildings
//   -DFSimPlayExit=T      report and exit T seconds after the game starts (for scripted runs)
//   -DFSimPlayShot=F      with -DFSimPlayExit, save a screenshot to the file F three seconds before it
namespace DFSimPlay
{
	void Register();
	void Unregister();
} // namespace DFSimPlay
