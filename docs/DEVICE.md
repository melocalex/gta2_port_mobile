# On the device: video, input, exit (and what is not done)

Nothing in this file has been run on a handheld. It records what the code does and what other TreeFrogUI ports do, read
from the TreeFrogUI ports collection (a fresh clone, read only) and from the sources of two accepted ports.

## What the firmware offers (from the accepted ports)

- Ports are launched through `roms/ports/<Name>.sh`, which runs the port's `run.sh`; `run.sh` has a hard-coded
  `PORT_DIR=/mnt/sdcard/roms/ports/<id>` and (for game-data ports) calls `/mnt/sdcard/cubegm/port_check.sh` with the id,
  the setup guide URL, a help image and the required files; the other ports end by logging to `log.txt` with an
  `EXIT CODE:` line.
- Accepted binaries are dynamically linked ELF executables (most are PIE; `diablo/devilutionx` is not), linked against the
  firmware's glibc (`/lib/ld.so.1`, symbols up to GLIBC_2.17 in `diablo`, `sorr`, `psychosomnium`), `libSDL-1.2.so.0`, `libstdc++`,
  `libgcc_s`, built with GCC 6.3.0 (Codescape GNU Tools 2018.09-02), tagged for GNU/Linux 2.6.32. The
  libraries are found through `LD_LIBRARY_PATH=/mnt/sdcard/cubegm/lib:/mnt/sdcard/cubegm/usr/lib`.
- **Video.** TreeFrogUI writes `/tmp/tfdevice.env` at boot (`TF_DEVICE`, `TF_PANEL_W`, `TF_PANEL_H`, `TF_ROTATE`,
  `TF_PRESENT`, `TF_DRIVER`). On the SF3000 family `TF_PRESENT=dispframe`: ports use SDL 1.2 (with
  `SDL_VIDEODRIVER=fbcon` or `dummy`) only for software surfaces and hand the finished frame to the display driver
  (`TF_DRIVER`, for example `/mnt/sdcard/cubegm/driver_sf3000.so`), which they `dlopen`; it exports
  `video_drivers_init`, `video_driver_deinit` and `video_driver_disp_frame(src, w, h, pitch)` and scales and rotates the
  frame to the 854x480 panel in hardware. SDL's own `SDL_VIDEO_FBCON_ROTATION` is reported to give a black screen on the
  SF3500. The R36SX and R36HD present with a direct framebuffer write (`TF_PRESENT=fbwrite`); the accepted ports do not
  support them. The GB350 (also 640x480, rotation 0) uses `TF_PRESENT=dispframe` with `driver_gb350.so`, like the SF3000
  family (TreeFrogUI `build_release.sh`, table `HJ`): `SDL_VIDEODRIVER=fbcon` is not expected to show anything there either.
- **Input.** The accepted ports read the pad from a System V shared-memory segment (`ftok("/tmp/joy_key", 'a')`, one bit
  per button, bit numbers overridable in `/mnt/sdcard/frogui/keymap.txt`), not from SDL events.

## What this port does

- **Video.** `src/sdl_front.cpp` renders into a 640x480 RGB565 buffer (or 320x240 and scales x2) and shows it with
  `SDL_SetVideoMode(W, H, 16, SDL_SWSURFACE)` + `SDL_Flip`, centred in the panel size from `TF_PANEL_W/H`. `run.sh` sets
  `SDL_VIDEODRIVER=fbcon`. **It has no `dlopen` display path and no rotation**: on the SF3000 family it will most likely
  show nothing. On the R36 family it might work through SDL's fbcon; unknown.
- **Input.** The 12 digital actions are bound (through the game's own registry-style control table) to the original's
  default keys, except special 2 (L2), which is Right Alt: the engine drops Space, Tab and Return while it believes Left
  Alt is held. A pad layer maps pad buttons to the actions (D-pad, A enter/exit, B attack, X jump/handbrake, Y special 1,
  L/R weapons, L2 special 2, R2 special 3, Start pause, Select Esc); on foot Up and Down walk and Left and Right turn.
  With `GTA2PORT_PADKEYS=1` (set by `run.sh`) the host keys that a RetroArch-style pad mapping produces are accepted:
  arrows, X, Z, S, A, Q, W, E, R, Return, Right Shift; a real Esc key is ignored. SDL joystick buttons and hat are also
  handled, with a guessed button numbering. **There is no shared-memory pad reader, so there is no pad input path for the
  SF3000 family.** The menus consume the key queue and a key that was held when a menu started counts only after it was
  released (without that, the keys of the menu were replayed inside the level and the key that confirmed the quit prompt
  also pressed "REPLAY PREVIOUS AREA").
- **Exit.** Select + Start held for half a second quits the port (15 presented frames; released earlier, the two presses
  only act as Select and Start). SIGTERM, SIGINT and SIGHUP also end it cleanly. In the game Select opens the original's quit
  prompt ("Is that it? Press the ENTER key to quit play. Press the ESC key to resume play."): A is the game's ENTER action,
  so it means "quit play" and leads to the "PLAYER QUIT!" results page, where BACK TO MAIN MENU leads to the menu (in a
  direct district boot, which has no menu, the run ends); Select, the Esc key, means "resume play"; Start and B do not close
  it. Start shows a PAUSED panel. The main menu's OPTIONS does nothing (the original starts an external
  program), and its QUIT shows the credits, which did not end by themselves in the emulator. `run.sh` passes SIGTERM,
  SIGINT and SIGHUP on to the game and writes `EXIT CODE:` to `log.txt`; the table of exit codes is in `docs/STATUS.md`.
- **Writes.** Saves go to `gamedata/player/`, the log to `log.txt`/`log.prev.txt`, all in the port folder. A save is
  written to `<name>.tmp` and renamed when complete; a save that is too short is moved aside as `<name>.bad` at start-up;
  `cannot write <path>: <reason>` in the log names a file that could not be written. `run.sh` also deletes
  `/mnt/sdcard/cubegm/port_error.txt`, as every accepted port does (a stale error flag of the checker); if `log.txt` cannot
  be written the game still starts and its output is dropped.
- **Network.** None.

- **Kernel.** The executable is static glibc 2.36 and is tagged "for GNU/Linux 3.2.0" (the accepted ports are tagged
  2.6.32). The firmware's kernel version has not been checked: an older kernel would refuse to start it.

## What a real device build needs

1. A dynamically linked build with GCC 6.3 against the firmware's glibc and `libSDL-1.2.so.0` (Debian 9's cross toolchain
   is GCC 6.3 with glibc 2.24; or the Codescape toolchain). A static glibc cannot `dlopen` the display driver.
2. A present backend: `dlopen(TF_DRIVER)`, `video_drivers_init`, `video_driver_disp_frame(frame, 640, 480, 1280)`.
3. A pad backend (shared-memory reader) or proof that SDL delivers the pad as keys.
4. A measurement of the frame rate and a decision on 640x480 or 320x240 internal.
