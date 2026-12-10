# Tests

- `rast_test.cpp`, `run_host.sh`, `run_mipsel.sh`: rasteriser tests. `sh tests/run_host.sh` builds them for the host with
  ASAN, UBSAN and float-cast-overflow checks (clang++ by default, `CXX=g++` also works); `sh tests/run_mipsel.sh` builds
  them for mipsel with the release compiler and runs them under qemu in the build container. Both exit non-zero on a failure.
- `runsh_test.py`, `runsh_test.sh`: the launcher `package/run.sh` (signals, an unwritable log, the exit code line), run
  from a small SD-card-like tree under qemu. `GTA2_DATA=... sh tests/runsh_test.sh [binary [run.sh]]`.
- `exact_list_test.sh`: boots a tree made of exactly the 109 listed files and compares frames with the full data folder.
- `regress_test.py`, `regress_test.sh`: regression tests for bugs found in v0.1.0-experimental, run in the build container
  under qemu with scripted input and judged on the game's own state, exit code and log. They need your game data:
  `GTA2_DATA=/path/to/your/data sh tests/regress_test.sh [binary] [name-part ...]`. The exit status is non-zero when a test
  fails. Run against the v0.1.0 binary they fail on the bugs that were fixed.
- `case_test.sh`, `minimal_data_test.sh`, `path_test.cpp`: experiments with your own copy of the game data, written for
  the developer's container layout (data mounted at `/w/data`, binary at `out/gta2`, scripts run through a container
  helper). Adjust the paths at the top before using them; they need game data and are not run by any build script.
