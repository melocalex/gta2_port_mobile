GTA2 for TreeFrogUI handhelds - EXPERIMENTAL, UNOFFICIAL, NOT TESTED ON A REAL DEVICE
=====================================================================================

This is an unofficial port of the engine of Grand Theft Auto 2 (PC, 1999, freeware release of 2004) to MIPS handhelds.
It is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive. It contains NO game data: you bring
your own copy (see gamedata/PUT-GAME-DATA-HERE.txt and docs/setup/gta2.md).

STATE: it runs on an emulator (qemu-user, MIPS32r2) on a PC: menus, the three districts, walking, entering and driving
cars, traffic, pedestrians. It has NEVER been started on a real handheld. It has no sound, no movies, no
network play. Whether anything appears on the screen of your device is unknown: see "Supported devices" in
docs/setup/gta2.md. If it does not work, send log.txt (written in this folder).

Install:  extract the release to the SD card root (roms/ports/gta2/ ...), copy your GTA2 "data" folder into
          roms/ports/gta2/gamedata/, then start "GTA2" under Games -> Ports.
Quit:     hold Select + Start for half a second. (The main menu's QUIT shows the credits, which did not end by
          themselves in the emulator; OPTIONS does nothing.)
Saves:    roms/ports/gta2/gamedata/player/  (a save that is too short is set aside as <name>.bad at the next start)
Logs:     roms/ports/gta2/log.txt (and log.prev.txt), ends with an EXIT CODE line.

Licence:  no licence is granted for this port's own code (all rights reserved). Parts come from other projects under
          their own terms; the executable is built from source that has no licence of its own. Read NOTICE.md first.
