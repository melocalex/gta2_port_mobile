#!/bin/sh
set -u

PORT_DIR=/mnt/sdcard/roms/ports/gta2
if ! /mnt/sdcard/cubegm/port_check.sh \
    gta2 \
    https://github.com/melocalex/gta2_port_mobile/blob/main/package/docs/setup/gta2.md \
    /mnt/sdcard/frogui/port-help/gta2.png \
    "$PORT_DIR" \
    gamedata/data/fstyle.sty gamedata/data/e.gxt gamedata/data/nyc.gci \
    gamedata/data/wil.sty gamedata/data/wil.gmp gamedata/data/wil.scr \
    gamedata/data/ste.sty gamedata/data/ste.gmp gamedata/data/ste.scr \
    gamedata/data/bil.sty gamedata/data/bil.gmp gamedata/data/bil.scr; then exit 0; fi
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
# Input: the handheld pad arrives as the RetroArch-default keys (arrows, X, Z, S, A, Q, W, E, R, Return, Right Shift)
# and is mapped to the game's 12 digital actions (see the controls table in docs/setup/gta2.md).
export GTA2PORT_PADKEYS=1

# Panel size from TreeFrogUI (written at boot); the 640x480 picture is centred when the panel is wider.
tf_get() { sed -n "s/^$1=//p" /tmp/tfdevice.env 2>/dev/null | tail -n 1; }
pw=$(tf_get TF_PANEL_W); ph=$(tf_get TF_PANEL_H)
case "$pw$ph" in
    ''|*[!0-9]*) ;;
    *) [ "$pw" -ge 640 ] && [ "$ph" -ge 480 ] && export GTA2PORT_SCREEN="${pw}x${ph}" ;;
esac

# The port's own output goes to log.txt in the port folder with an exit code line per run; the previous run is kept
# as log.prev.txt.
[ -f "$PORT_DIR/log.txt" ] && cp "$PORT_DIR/log.txt" "$PORT_DIR/log.prev.txt"
: > "$PORT_DIR/log.txt"
rc=0
"$PORT_DIR/gta2.mipsel" "$PORT_DIR/gamedata" < /dev/null >> "$PORT_DIR/log.txt" 2>&1 || rc=$?
echo "EXIT CODE: $rc" >> "$PORT_DIR/log.txt"
exit "$rc"
