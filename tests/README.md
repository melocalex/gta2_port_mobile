# Tests

- `rast_test.cpp`, `run_host.sh`: rasteriser tests (host build with ASAN/UBSAN; also built for mipsel and run under qemu).
  `sh tests/run_host.sh` needs a C++ compiler (clang++ by default, `CXX=g++` also works).
- `case_test.sh`, `minimal_data_test.sh`, `path_test.cpp`: experiments with your own copy of the game data, written for
  the developer's container layout (data mounted at `/w/data`, binary at `out/gta2`, scripts run through a container
  helper). Adjust the paths at the top before using them; they need game data and are not run by any build script.
