#!/bin/sh
# Fetch gta2_re at a pinned commit, apply the patch series, cross-compile for mipsel (MIPS32r2, little endian, static)
# inside a Docker container, and write build/out/gta2.mipsel (stripped) plus its SHA-256.
#
#   sh scripts/fetch_and_build.sh            (needs: git, docker, network access to github.com and debian.org)
#
# What it downloads (none of it is stored in this repository):
#   * gta2_re (CriminalRETeam), pinned commit RE_PIN     -> build/gta2_re    (matching decompilation of the game; NO licence file)
#   * gta2-browser (M1sterMo), pinned commit BROWSER_PIN -> build/gta2-browser (only its patches 0001-0009 and 0012 are used)
#   * inside the image: Debian bookworm cross toolchain (GCC 12.2), SDL 1.2 (libsdl-org/SDL-1.2, pinned commit)
# Then it applies, in this order: the 10 gta2-browser compile/start-up patches, then patches/0100-*.patch and 0101-*.patch.
set -eu

RE_URL=https://github.com/CriminalRETeam/gta2_re.git
RE_PIN=02de8beeb766644417f195d360eba33af0ee491f
BROWSER_URL=https://github.com/M1sterMo/gta2-browser.git
BROWSER_PIN=ad4cb1aa19eee9d764fb9747f494674b8bc128b6
BROWSER_PATCHES="0001 0002 0003 0004 0005 0006 0007 0008 0009 0012"
IMAGE=gta2-port-build

HERE=$(cd "$(dirname "$0")/.." && pwd)
cd "$HERE"

fail() { echo "fetch_and_build.sh: $*" >&2; exit 1; }
need() { command -v "$1" >/dev/null 2>&1 || fail "'$1' is not installed ($2)"; }
need git "https://git-scm.com/"
need docker "Docker is used to cross-compile; see docker/Dockerfile"
docker info >/dev/null 2>&1 || fail "the Docker daemon is not running"

fetch_pinned() { # dir url pin
  rm -rf "$1"
  git init -q "$1"
  git -C "$1" remote add origin "$2"
  git -C "$1" fetch -q --depth 1 origin "$3" || fail "could not fetch $2 at $3 (network? commit removed?)"
  git -C "$1" checkout -q FETCH_HEAD
  [ "$(git -C "$1" rev-parse HEAD)" = "$3" ] || fail "$2: fetched commit is not the pinned one"
}

echo "== fetching gta2_re at $RE_PIN"
mkdir -p build
fetch_pinned build/gta2_re "$RE_URL" "$RE_PIN"
echo "== fetching gta2-browser at $BROWSER_PIN (for its patches only)"
fetch_pinned build/gta2-browser "$BROWSER_URL" "$BROWSER_PIN"

echo "== applying patches"
for n in $BROWSER_PATCHES; do
  set -- build/gta2-browser/port/patches/"$n"-*.patch
  [ -f "$1" ] || fail "missing upstream patch $n"
  git -C build/gta2_re -c user.name=gta2-port -c user.email=gta2-port@localhost am -q "../gta2-browser/${1#build/gta2-browser/}" \
    || fail "upstream patch $n did not apply"
done
for p in patches/01*.patch; do
  git -C build/gta2_re apply --unidiff-zero --whitespace=nowarn "../../$p" || fail "$p did not apply"
  echo "applied $p"
done

echo "== building the container image $IMAGE (first time: downloads and builds SDL 1.2, a few minutes)"
docker build -q -t "$IMAGE" docker >/dev/null || fail "docker build failed"

echo "== compiling (static mipsel binary; the first run takes about 10 minutes)"
docker run --rm -v "$HERE":/src -w /src "$IMAGE" sh -c '
  set -eu
  python3 scripts/case_aliases.py build/gta2_re build/out/case-aliases
  make -j"$(nproc)" CORE=build/gta2_re OUT=build/out OPT=-Os
  mipsel-linux-gnu-strip -s -o build/out/gta2.mipsel build/out/gta2
  bid() { mipsel-linux-gnu-readelf -n "$1" | sed -n "s/.*Build ID: //p"; }
  [ -n "$(bid build/out/gta2.mipsel)" ] && [ "$(bid build/out/gta2.mipsel)" = "$(bid build/out/gta2)" ] || { echo "Build IDs of gta2 and gta2.mipsel differ"; exit 1; }
  {
    echo "gta2.mipsel build information (v0.1.1-experimental)"
    echo "compiler:  $(mipsel-linux-gnu-g++ --version | head -n 1)"
    echo "linker:    $(mipsel-linux-gnu-ld --version | head -n 1)"
    echo "C++ flags: $(make -s CORE=build/gta2_re OUT=build/out OPT=-Os flags) (src/rast.cpp: -O2)"
    echo "link:      static, --gc-sections, stripped with strip -s"
    echo "file:      $(file -b build/out/gta2.mipsel)"
    echo "needed:    $(mipsel-linux-gnu-readelf -d build/out/gta2.mipsel 2>&1 | grep -c NEEDED) shared libraries"
    echo "build id:  $(bid build/out/gta2.mipsel)"
    echo "debug:     gta2.mipsel.debug, a separate release file, is this same build before strip (same build id). A crash in"
    echo "           log.txt prints \"[crash] ... pc=<hex> ra=<hex>\" and \"backtrace: <addresses>\"; resolve them with a MIPS toolchain:"
    echo "           mipsel-linux-gnu-addr2line -f -C -e gta2.mipsel.debug <hex> <hex> ...   (function names; the build has no line numbers)"
    echo "gta2_re:   '"$RE_PIN"' + 10 gta2-browser patches (ad4cb1a) + patches/0100, 0101"
  } > build/out/BUILD-INFO.txt
' || fail "compilation failed"

echo "== result"
ls -l build/out/gta2.mipsel
if command -v sha256sum >/dev/null 2>&1; then sha256sum build/out/gta2.mipsel; else shasum -a 256 build/out/gta2.mipsel; fi
echo "Next: sh scripts/build_release.sh"
