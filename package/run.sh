#!/bin/sh
set -u

PORT_DIR=/mnt/sdcard/roms/ports/gta2
# The files the engine cannot start without (it stops with a "Fatal Error" that only reaches log.txt): the 33 that every
# start opens (text, car data, keyboard table, demo replays, front-end pictures) and the style, map and script of each
# of the three districts. Spelled as in the release; package/gamedata/FILE-LIST.txt has all of them with their sizes.
COMMON="gamedata/data/e.gxt gamedata/data/fstyle.sty gamedata/data/nyc.gci gamedata/data/Keyboard/ENG_KB.cfg
 gamedata/data/attract/attr1.rep gamedata/data/attract/attr2.rep gamedata/data/attract/attr3.rep gamedata/data/test1.seq
 gamedata/data/frontend/1.tga gamedata/data/frontend/1_Options.tga gamedata/data/frontend/1_Play.tga
 gamedata/data/frontend/1_Quit.tga gamedata/data/frontend/2.tga gamedata/data/frontend/2_Bonus1.tga
 gamedata/data/frontend/2_Bonus2.tga gamedata/data/frontend/2_Bonus3.tga gamedata/data/frontend/2_League.tga
 gamedata/data/frontend/2_Level1.tga gamedata/data/frontend/2_Level2.tga gamedata/data/frontend/2_Level3.tga
 gamedata/data/frontend/2_Name.tga gamedata/data/frontend/2_Restart.tga gamedata/data/frontend/3.tga
 gamedata/data/frontend/3_Tables.tga gamedata/data/frontend/Credits.tga gamedata/data/frontend/DemoInfo.tga
 gamedata/data/frontend/GameComplete.tga gamedata/data/frontend/LevelComplete.tga gamedata/data/frontend/MPLose.tga
 gamedata/data/frontend/Mask.tga gamedata/data/frontend/Mask2.tga gamedata/data/frontend/Mask3.tga
 gamedata/data/frontend/PlayerDead.tga"
DISTRICTS="gamedata/data/wil.sty gamedata/data/wil.gmp gamedata/data/wil.SCR
 gamedata/data/ste.sty gamedata/data/ste.gmp gamedata/data/ste.SCR
 gamedata/data/bil.sty gamedata/data/bil.gmp gamedata/data/bil.scr"
# shellcheck disable=SC2086
if ! /mnt/sdcard/cubegm/port_check.sh \
    gta2 \
    https://github.com/melocalex/gta2_port_mobile/blob/main/package/docs/setup/gta2.md \
    /mnt/sdcard/frogui/port-help/gta2.png \
    "$PORT_DIR" \
    $COMMON $DISTRICTS; then exit 0; fi
rm -f /mnt/sdcard/cubegm/port_error.txt

# The engine reads data/ below its game root and writes saves to player/ there, so the root is gamedata/: what you
# copy in and what the game creates stay in that one folder. Nothing is written outside the port folder.
cd "$PORT_DIR/gamedata" || exit 1
mkdir -p player
export HOME="$PORT_DIR"
export LD_LIBRARY_PATH=/mnt/sdcard/cubegm/lib:/mnt/sdcard/cubegm/usr/lib:${LD_LIBRARY_PATH:-}

# Video: SDL 1.2 is built into the binary and draws into a software surface; fbcon lets SDL_SetVideoMode() succeed.
# UNTESTED on a real device. Devices that show frames only through TreeFrogUI's display driver (SF3000 family) need
# a different present path that this build does not have yet; see docs/setup/gta2.md ("Supported devices").
export SDL_VIDEODRIVER=fbcon
export SDL_NOMOUSE=1
# Input: the pad is EXPECTED (unverified) to arrive as the keys arrows, X, Z, S, A, Q, W, E, R, Return, Right Shift
# (RetroArch desktop defaults, plus E and R for L2 and R2) and is mapped to the game's 12 digital actions (see the controls
# table in docs/setup/gta2.md). This build does not read the firmware's /tmp/joy_key shared memory.
export GTA2PORT_PADKEYS=1

# Panel size from TreeFrogUI (written at boot); the 640x480 picture is centred when the panel is wider.
tf_get() { sed -n "s/^$1=//p" /tmp/tfdevice.env 2>/dev/null | tail -n 1; }
pw=$(tf_get TF_PANEL_W); ph=$(tf_get TF_PANEL_H)
case "$pw$ph" in
    ''|*[!0-9]*) ;;
    *) [ "$pw" -ge 640 ] && [ "$ph" -ge 480 ] && export GTA2PORT_SCREEN="${pw}x${ph}" ;;
esac

# The port's own output goes to log.txt in the port folder with an exit code line per run; the previous run is kept
# as log.prev.txt. A log that cannot be written (read-only or full card) must not stop the game: `: > file` is a
# special built-in, so in dash/ash a failed redirection would end this whole script; it runs in a subshell instead.
LOG="$PORT_DIR/log.txt"
[ -f "$LOG" ] && cp "$LOG" "$PORT_DIR/log.prev.txt" 2>/dev/null
if ! ( : > "$LOG" ) 2>/dev/null; then LOG=/dev/null; fi

# The game runs in the background so that this script can pass a signal on to it: killed with SIGTERM (the launcher
# stops the port), a script that waited in the foreground left the game running and wrote no EXIT CODE line.
"$PORT_DIR/gta2.mipsel" "$PORT_DIR/gamedata" < /dev/null >> "$LOG" 2>&1 &
pid=$!
trap 'kill -TERM "$pid" 2>/dev/null' TERM INT HUP
rc=0
while :; do
    wait "$pid"; rc=$?
    # more than 128 with the game still there (or not yet collected): wait was cut short by a signal, the trap has run
    if [ "$rc" -gt 128 ] && kill -0 "$pid" 2>/dev/null; then continue; fi
    break
done
trap - TERM INT HUP
echo "EXIT CODE: $rc" >> "$LOG"
exit "$rc"
