# Tests

- `rast_test.cpp`, `run_host.sh`: rasteriser tests (host build with ASAN/UBSAN; also built for mipsel and run under qemu).
  `sh tests/run_host.sh` needs a C++ compiler (clang++ by default, `CXX=g++` also works).
- `regress_test.py`, `regress_test.sh`: regression tests for bugs found in v0.1.0-experimental, run in the build container
  under qemu with scripted input and judged on the game's own state, exit code and log. They need your game data:
  `GTA2_DATA=/path/to/your/data sh tests/regress_test.sh [binary] [name-part ...]`. The exit status is non-zero when a test
  fails. Run against the v0.1.0 binary they fail on the bugs that were fixed.
- `case_test.sh`, `minimal_data_test.sh`, `path_test.cpp`: experiments with your own copy of the game data, written for
  the developer's container layout (data mounted at `/w/data`, binary at `out/gta2`, scripts run through a container
  helper). Adjust the paths at the top before using them; they need game data and are not run by any build script.
