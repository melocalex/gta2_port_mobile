#!/bin/sh
# The rasteriser tests (tests/rast_test.cpp) built for mipsel with the release compiler and run under qemu-user in the
# build container (the MIPS floating point of the 74Kf model, not the host's). Exits non-zero when a test fails.
#   sh tests/run_mipsel.sh
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
exec docker run --rm -v "$HERE":/work -w /work gta2-port-build sh -c '
  set -eu
  mkdir -p /tmp/rt
  mipsel-linux-gnu-g++ -std=gnu++14 -O2 -mips32r2 -mhard-float -EL -static -w tests/rast_test.cpp src/rast.cpp src/rast_ref.cpp -o /tmp/rt/rast_test
  qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu /tmp/rt/rast_test
'
