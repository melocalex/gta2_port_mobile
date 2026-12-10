#!/bin/sh
# Hard rule of this project: no game data files, no extracted assets, no gta2_re source tree, no installer files, no
# personal paths or secrets in the repository or in a release. Fails (exit 1) when anything is found.
# One narrow exception: the repository (never a release archive) may hold screenshots, frames that the port rendered,
# as PNG files under docs/img/screens/, for the README.
#
#   sh scripts/check_no_game_data.sh                      checks the repository (tracked and untracked, not ignored)
#   sh scripts/check_no_game_data.sh --zip release.zip    checks the contents of a release archive
set -u
HERE=$(cd "$(dirname "$0")/.." && pwd)
FAILS=0
bad() { echo "FAIL: $*"; FAILS=$((FAILS + 1)); }

SCAN=$(mktemp -d "${TMPDIR:-/tmp}/gta2check.XXXXXX") || exit 2
trap 'rm -rf "$SCAN"' EXIT INT TERM

INZIP=0
if [ "${1:-}" = "--zip" ]; then
  [ -f "${2:-}" ] || { echo "usage: $0 [--zip file.zip]" >&2; exit 2; }
  INZIP=1
  MODE="release archive $2"
  unzip -q "$2" -d "$SCAN/tree" || { echo "cannot unpack $2" >&2; exit 2; }
  ROOT=$SCAN/tree
  ( cd "$ROOT" && find . -type f | sed 's|^\./||' | sort ) > "$SCAN/files"
  ALLOWED_BINARIES="roms/ports/gta2/gta2.mipsel roms/ports/gta2/boxart.png roms/ports/gta2/install.png roms/ports/.res/GTA2.png frogui/port-help/gta2.png"
else
  MODE="repository $HERE"
  ROOT=$HERE
  if [ -d "$HERE/.git" ] && command -v git >/dev/null 2>&1; then
    ( cd "$HERE" && git ls-files -co --exclude-standard | sort ) > "$SCAN/files"
  else
    ( cd "$HERE" && find . -type f -not -path './.git/*' -not -path './build/*' -not -path './dist/*' | sed 's|^\./||' | sort ) > "$SCAN/files"
  fi
  ALLOWED_BINARIES="package/boxart.png package/install.png"
fi
echo "check_no_game_data: scanning $MODE ($(wc -l < "$SCAN/files" | tr -d ' ') files)"

# 1. forbidden file names and extensions (game data, installer, media made from the game, saves)
while IFS= read -r f; do
  lower=$(printf '%s' "$f" | tr 'A-Z' 'a-z')
  case "$lower" in
    *.sty|*.gmp|*.scr|*.gxt|*.wav|*.raw|*.sdt|*.bik|*.tga|*.gci|*.rep|*.seq|*.mmp|*.hsc|*.dat|*.cab|*.hdr|*.msi|*.exe|*.dll|*.sav )
      bad "game data or installer file type: $f" ;;
    *.mp4|*.mov|*.webm|*.avi|*.mkv|*.gif|*.bmp|*.ppm|*.rgb565|*.jpg|*.jpeg|*.png|*.zip|*.7z|*.rar|*.iso|*.bin|*.o|*.a|*.so|*.mipsel )
      allowed=0
      for a in $ALLOWED_BINARIES; do [ "$f" = "$a" ] && allowed=1; done
      case "$f" in docs/img/screens/*.png) [ "$INZIP" = 0 ] && allowed=1 ;; esac
      [ "$allowed" = 1 ] || bad "image, video, archive or binary file that is not on the allow-list: $f" ;;
  esac
  case "$f" in
    gta2_re/*|build/*|dist/*|*/gta2_re/*|*/data/*|data/*|core/*|*/Source/*|Source/*|player/*|*/player/*)
      bad "forbidden location (decompilation tree, game data folder, build output or saves): $f" ;;
  esac
done < "$SCAN/files"

# 2. the allow-listed binaries must be what they claim
for s in $(grep '^docs/img/screens/.*\.png$' "$SCAN/files"); do
  [ -f "$ROOT/$s" ] || continue
  head -c 8 "$ROOT/$s" | od -An -c | grep -q 'P   N   G' || bad "$s is not a PNG"
done
for a in $ALLOWED_BINARIES; do
  [ -f "$ROOT/$a" ] || continue
  case "$a" in
    *.png) head -c 8 "$ROOT/$a" | od -An -c | grep -q 'P   N   G' || bad "$a is not a PNG" ;;
    *.mipsel)
      # ELF, 32-bit, little endian, machine MIPS (8)
      hdr=$(head -c 20 "$ROOT/$a" | od -An -tx1 | tr -d ' \n')
      case "$hdr" in 7f454c460101*) ;; *) bad "$a is not a 32-bit little-endian ELF" ;; esac
      [ "$(printf '%s' "$hdr" | cut -c37-40)" = "0800" ] || bad "$a is not a MIPS ELF (e_machine)" ;;
  esac
done

# 3. file size sanity: no file over 5 MB except the release binary
while IFS= read -r f; do
  [ -f "$ROOT/$f" ] || continue
  size=$(wc -c < "$ROOT/$f" | tr -d ' ')
  if [ "$size" -gt 5242880 ]; then bad "file larger than 5 MB: $f ($size bytes)"; fi
done < "$SCAN/files"

# 4. content: decompilation markers and original source paths, personal paths and user names, secrets
# (text files only; this script is excluded because it contains the patterns)
while IFS= read -r f; do
  [ -f "$ROOT/$f" ] || continue
  case "$f" in scripts/check_no_game_data.sh) continue ;; esac
  grep -Iq . "$ROOT/$f" 2>/dev/null || continue    # skip binary files
  case "$f" in
    patches/*) ;;
    *) if grep -nE 'MATCH_FUNC\(|WIP_FUNC\(|STUB_FUNC\(' "$ROOT/$f" >/dev/null 2>&1; then bad "gta2_re decompilation markers in $f"; fi ;;
  esac
  if grep -nF 'Splitting\Gta2' "$ROOT/$f" >/dev/null 2>&1; then bad "original source path of gta2.exe in $f"; fi
  if grep -nE '/Users/[A-Za-z]|/home/[a-z]|C:\\Users\\|\b[Aa]lex\b' "$ROOT/$f" >/dev/null 2>&1; then bad "personal path or user name in $f"; fi
  if grep -nE 'ghp_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|AKIA[0-9A-Z]{16}|-----BEGIN [A-Z ]*PRIVATE KEY|[Aa][Pp][Ii][_-]?[Kk][Ee][Yy][[:space:]]*[=:][[:space:]]*[A-Za-z0-9]{12,}|[Pp]assword[[:space:]]*=[[:space:]]*[^[:space:]]' "$ROOT/$f" >/dev/null 2>&1; then bad "possible secret in $f"; fi
done < "$SCAN/files"

if [ "$FAILS" -eq 0 ]; then
  echo "check_no_game_data: OK, nothing forbidden found"
  exit 0
fi
echo "check_no_game_data: $FAILS problem(s) found"
exit 1
