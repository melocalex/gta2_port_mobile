#!/bin/sh
# Runs the TreeFrogUI ports collection's own checks (tools/validate_ports.py and tools/build_release.py, the two steps
# of its CI) on this port, in a throw-away copy of the collection: it clones tzubertowski/TreeFrogUI_PortsCollection
# into build/collection, drops package/ + the built binary in as ports/gta2, records ports/gta2/source as a gitlink (the
# validator insists on a source submodule) and runs the validator. Needs git, python3 (venv + pip: installs jsonschema),
# network access, and a built binary (scripts/fetch_and_build.sh). Nothing is pushed anywhere.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
cd "$HERE"
fail() { echo "validate_package.sh: $*" >&2; exit 1; }
[ -f build/out/gta2.mipsel ] || fail "build/out/gta2.mipsel is missing: run scripts/fetch_and_build.sh first"
COL=build/collection
rm -rf "$COL"
git clone -q --depth 1 https://github.com/tzubertowski/TreeFrogUI_PortsCollection.git "$COL" || fail "could not clone the collection"
mkdir -p "$COL/ports/gta2" "$COL/docs/setup"
( cd package && tar cf - . ) | ( cd "$COL/ports/gta2" && tar xf - )
cp build/out/gta2.mipsel "$COL/ports/gta2/gta2.mipsel"
chmod 755 "$COL/ports/gta2/gta2.mipsel" "$COL/ports/gta2/run.sh"
cp package/docs/setup/gta2.md "$COL/docs/setup/gta2.md"
mkdir -p "$COL/ports/gta2/source"
SHA=$(git rev-parse --verify -q HEAD 2>/dev/null || echo 0000000000000000000000000000000000000000)
git -C "$COL" update-index --add --cacheinfo "160000,$SHA,ports/gta2/source"
python3 -m venv "$COL/.venv"
"$COL/.venv/bin/pip" -q install -r "$COL/requirements.txt"
( cd "$COL" && .venv/bin/python tools/validate_ports.py && .venv/bin/python tools/build_release.py \
    && unzip -l dist/TreeFrogUI-Ports-requiring-game-data.zip | grep 'roms/ports/gta2/' | head -40 )
