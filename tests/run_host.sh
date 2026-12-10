#!/bin/sh
# Host (macOS/Linux) build of the rasteriser tests with ASAN+UBSAN.
cd "$(dirname "$0")/.." && mkdir -p out/host
${CXX:-clang++} -std=c++14 -O1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=undefined -Wall -Wextra -Wno-unused-parameter \
  tests/rast_test.cpp src/rast.cpp src/rast_ref.cpp -o out/host/rast_test && out/host/rast_test
