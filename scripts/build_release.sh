#!/bin/sh
# Builds the release archive dist/gta2_port_mobile-v0.1.0-experimental-mipsel.zip (SD-card-root layout, like the other
# TreeFrogUI ports) from package/ and build/out/gta2.mipsel, plus dist/SHA256SUMS. Builds only: it publishes nothing.
#   sh scripts/fetch_and_build.sh && sh scripts/build_release.sh
set -eu
VERSION=0.1.0
NAME=gta2_port_mobile-v$VERSION-experimental-mipsel
HERE=$(cd "$(dirname "$0")/.." && pwd)
cd "$HERE"
fail() { echo "build_release.sh: $*" >&2; exit 1; }
command -v zip >/dev/null 2>&1 || fail "'zip' is not installed"

BIN=build/out/gta2.mipsel
[ -f "$BIN" ] || fail "$BIN is missing: run scripts/fetch_and_build.sh first"
sh scripts/check_no_game_data.sh || fail "the repository check failed"

# the executable must be a 32-bit little-endian MIPS ELF (what TreeFrogUI's own validator also checks)
python3 - "$BIN" <<'PY' || fail "$BIN is not a little-endian 32-bit MIPS ELF"
import struct, sys
h = open(sys.argv[1], 'rb').read(20)
ok = len(h) == 20 and h[:6] == b'\x7fELF\x01\x01' and struct.unpack_from('<H', h, 18)[0] == 8
sys.exit(0 if ok else 1)
PY

STAGE=dist/stage
rm -rf "$STAGE" "dist/$NAME.zip"
PORT=$STAGE/roms/ports/gta2
mkdir -p "$PORT" "$STAGE/roms/ports/.res"
# package/ without anything that is not meant for the card
( cd package && find . -type f | sed 's|^\./||' ) | while IFS= read -r f; do
  mkdir -p "$PORT/$(dirname "$f")"
  cp -p "package/$f" "$PORT/$f"
done
cp -p "$BIN" "$PORT/gta2.mipsel"
chmod 755 "$PORT/gta2.mipsel" "$PORT/run.sh"
[ -f build/out/BUILD-INFO.txt ] && cp build/out/BUILD-INFO.txt "$PORT/BUILD-INFO.txt"
# launcher and box art as the collection's release builder lays them out
printf '#!/bin/sh\nset -eu\nexec /mnt/sdcard/roms/ports/gta2/run.sh "$@"\n' > "$STAGE/roms/ports/GTA2.sh"
chmod 755 "$STAGE/roms/ports/GTA2.sh"
cp -p package/boxart.png "$STAGE/roms/ports/.res/GTA2.png"

sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
( cd "$PORT" && sha gta2.mipsel ) > "$PORT/SHA256SUMS"
( cd "$STAGE" && zip -q -X -r "../$NAME.zip" roms )
( cd dist && sha "$NAME.zip" > SHA256SUMS && ( cd "../$PORT" && sha gta2.mipsel | sed 's|  gta2.mipsel|  roms/ports/gta2/gta2.mipsel|' ) >> SHA256SUMS )
sh scripts/check_no_game_data.sh --zip "dist/$NAME.zip" || fail "the release archive check failed"
echo "== dist/$NAME.zip"
unzip -l "dist/$NAME.zip"
cat dist/SHA256SUMS
