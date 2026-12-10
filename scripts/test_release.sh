#!/bin/sh
# Tests the release archive as a user would use it, in the emulator: unpacks the zip like onto an SD card, puts YOUR copy
# of the game data into roms/ports/gta2/gamedata/data (a symlink here instead of a copy, to save time), and runs the
# package's own run.sh from the unpacked tree under qemu-user (MIPS 74Kf) with scripted input, capturing frames.
#
#   GTA2_DATA=/path/to/your/data sh scripts/test_release.sh [dist/<release>.zip]
#
# Substitutions the test needs (everything else in run.sh runs unchanged; the diff is printed):
#   1. the binary is started through qemu-mipsel-static (the container has no binfmt for MIPS);
#   2. SDL_VIDEODRIVER=dummy instead of fbcon (the container has no framebuffer);
#   3. TreeFrogUI's /mnt/sdcard/cubegm/port_check.sh does not exist here: a stand-in that only checks the listed files exist.
# Frames and the capture folder are outside the port folder on purpose (/mnt/sdcard/shots).
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
ZIP=${1:-$(ls "$HERE"/dist/gta2_port_mobile-*.zip | head -n 1)}
[ -f "$ZIP" ] || { echo "no release zip (run scripts/build_release.sh)" >&2; exit 1; }
[ -n "${GTA2_DATA:-}" ] && [ -d "$GTA2_DATA" ] || { echo "set GTA2_DATA to your copy of the game's data folder" >&2; exit 1; }
OUT=${TEST_OUT:-$HERE/build/release-test}
rm -rf "$OUT"; mkdir -p "$OUT/sdcard" "$OUT/shots"
unzip -q "$ZIP" -d "$OUT/sdcard"
ls -la "$OUT/sdcard/roms/ports" "$OUT/sdcard/roms/ports/gta2"

docker run --rm -v "$OUT":/t -v "$GTA2_DATA":/gamedata-src:ro gta2-port-build sh -c '
  set -eu
  mkdir -p /mnt/sdcard/cubegm /mnt/sdcard/frogui/port-help
  cp -R /t/sdcard/roms /mnt/sdcard/roms
  P=/mnt/sdcard/roms/ports/gta2
  cat > /mnt/sdcard/cubegm/port_check.sh <<"EOS"
#!/bin/sh
# stand-in for TreeFrogUI port_check.sh: id guide-url help-png port-dir file...
id=$1; dir=$4; shift 4; miss=0
for f in "$@"; do [ -e "$dir/$f" ] || { echo "port_check (stand-in): missing $f" >&2; miss=1; }; done
exit $miss
EOS
  chmod +x /mnt/sdcard/cubegm/port_check.sh
  echo "== 1. without game data: the checker must stop the launch"
  sed -e "s|\"\$PORT_DIR/gta2.mipsel\"|qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu \"\$PORT_DIR/gta2.mipsel\"|" -e "s|SDL_VIDEODRIVER=fbcon|SDL_VIDEODRIVER=dummy|" $P/run.sh > /tmp/run_test.sh
  echo "== substitutions applied to run.sh:"; diff $P/run.sh /tmp/run_test.sh || true
  sh /tmp/run_test.sh; echo "run.sh exit code without data: $? (log.txt exists: $([ -f $P/log.txt ] && echo yes || echo no))"
  echo "== 2. with game data"
  ln -s /gamedata-src $P/gamedata/data
  export GTA2PORT_FAKECLOCK=30 GTA2PORT_FRAMES=420 GTA2PORT_SHOT=50,200,300,420 GTA2PORT_OUT=/t/shots
  export GTA2PORT_SCRIPT="${TEST_SCRIPT:-60:A:tap,100:A:tap,140:A:tap}"
  rc=0; sh /tmp/run_test.sh || rc=$?
  echo "run.sh exit code: $rc"; echo "--- log.txt:"; grep -v "^fopen(\"[D-Z]:" $P/log.txt | grep -E "^\[(done|shot)|EXIT CODE|crash|Fatal" || true
  echo "--- files written below the port folder:"; ( cd $P && find . -newer /tmp/run_test.sh -type f | sort ) || true
  echo "--- anything written outside the port folder (besides the capture folder)?"
  find /mnt/sdcard -newer /tmp/run_test.sh -type f -not -path "$P/*" -not -path "/mnt/sdcard/shots/*" | head || true
'
ls -la "$OUT/shots"
