#!/usr/bin/env python3
# Tests of the launcher package/run.sh (signals, an unwritable log, the exit code line). Runs INSIDE the gta2-port-build
# container, started by tests/runsh_test.sh. Builds a small TreeFrogUI-like tree in /mnt/sdcard, runs the launcher from it
# under qemu (three substitutions, as in scripts/test_release.sh: the binary runs through qemu, the video driver is
# "dummy", and the firmware's port_check.sh is a stand-in) and prints PASS/FAIL per test; exit status 1 when one failed.
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time

BIN = os.environ.get("BIN", "/p/gta2.mipsel")
RUNSH = os.environ.get("RUNSH", "/pkg/run.sh")
SD = "/mnt/sdcard"
P = SD + "/roms/ports/gta2"
QEMU = "qemu-mipsel-static -cpu 74Kf -L /usr/mipsel-linux-gnu"


def setup():
    shutil.rmtree(SD, ignore_errors=True)
    os.makedirs(SD + "/cubegm")
    os.makedirs(SD + "/frogui/port-help")
    os.makedirs(P + "/gamedata")
    shutil.copy(BIN, P + "/gta2.mipsel")
    os.chmod(P + "/gta2.mipsel", 0o755)
    os.symlink("/gamedata", P + "/gamedata/data")
    with open(SD + "/cubegm/port_check.sh", "w") as f:
        f.write('#!/bin/sh\nid=$1; dir=$4; shift 4; miss=0\n'
                'for f in "$@"; do [ -e "$dir/$f" ] || { echo "port_check (stand-in): missing $f" >&2; miss=1; }; done\nexit $miss\n')
    os.chmod(SD + "/cubegm/port_check.sh", 0o755)
    text = open(RUNSH).read()
    assert '"$PORT_DIR/gta2.mipsel"' in text and "SDL_VIDEODRIVER=fbcon" in text
    text = text.replace('"$PORT_DIR/gta2.mipsel"', QEMU + ' "$PORT_DIR/gta2.mipsel"').replace("SDL_VIDEODRIVER=fbcon", "SDL_VIDEODRIVER=dummy")
    with open("/tmp/run_test.sh", "w") as f:
        f.write(text)


def qemu_pids():
    return subprocess.run(["pidof", "qemu-mipsel-static"], capture_output=True, text=True).stdout.split()


def kill_leftovers():
    for pid in qemu_pids():
        try:
            os.kill(int(pid), signal.SIGKILL)
        except OSError:
            pass
    time.sleep(0.3)


def log_lines():
    try:
        return open(P + "/log.txt", errors="replace").read().splitlines()
    except OSError:
        return []


def start(env_extra):
    env = dict(os.environ)
    env.update(env_extra)
    return subprocess.Popen(["sh", "/tmp/run_test.sh"], env=env, start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def finish(p, wait=25):
    try:
        return p.wait(timeout=wait)
    except subprocess.TimeoutExpired:
        return None


TESTS = []


def test(fn):
    TESTS.append(fn)
    return fn


def need(cond, msg):
    if not cond:
        raise AssertionError(msg)


@test
def normal_run_writes_the_exit_code_line():
    p = start({"GTA2PORT_FAKECLOCK": "30", "GTA2PORT_FRAMES": "100", "GTA2PORT_DISTRICT": "wil"})
    rc = finish(p)
    need(rc == 0, "exit code %s" % rc)
    need(log_lines()[-1:] == ["EXIT CODE: 0"], "last log line: %s" % log_lines()[-1:])


@test
def sigterm_to_the_launcher_reaches_the_game():
    """A SIGTERM to the shell script left the game running (orphaned) and wrote no EXIT CODE line."""
    p = start({"GTA2PORT_DISTRICT": "wil"})
    time.sleep(8)
    p.send_signal(signal.SIGTERM)
    rc = finish(p, 20)
    time.sleep(1)
    alive = qemu_pids()
    kill_leftovers()
    need(rc is not None, "the launcher did not end 20 s after SIGTERM")
    need(not alive, "the game is still running after the launcher ended (orphaned)")
    need(any(l.startswith("EXIT CODE:") for l in log_lines()), "no EXIT CODE line in log.txt")


@test
def sigterm_to_the_whole_group_ends_cleanly():
    p = start({"GTA2PORT_DISTRICT": "wil"})
    time.sleep(8)
    os.killpg(p.pid, signal.SIGTERM)
    rc = finish(p, 20)
    time.sleep(1)
    alive = qemu_pids()
    kill_leftovers()
    need(rc is not None and not alive, "the launcher or the game is still running 20 s after SIGTERM to the group")
    need(any(l.startswith("EXIT CODE:") for l in log_lines()), "no EXIT CODE line in log.txt")


@test
def unwritable_log_does_not_stop_the_game():
    """`: > log.txt` failing ended the script in dash before the game started (read-only or full card)."""
    shutil.rmtree(P + "/log.txt", ignore_errors=True)
    if os.path.exists(P + "/log.txt"):
        os.unlink(P + "/log.txt")
    os.mkdir(P + "/log.txt")  # a directory cannot be opened for writing, as root too
    shutil.rmtree(P + "/gamedata/player", ignore_errors=True)
    p = start({"GTA2PORT_FAKECLOCK": "30", "GTA2PORT_FRAMES": "60", "GTA2PORT_DISTRICT": "wil"})
    rc = finish(p)
    os.rmdir(P + "/log.txt")
    need(rc == 0, "exit code %s" % rc)
    need(os.path.exists(P + "/gamedata/player/hiscores.hsc"), "the game did not run (no save files were made)")


@test
def checked_names_are_spelled_as_in_the_real_data_folder():
    """TreeFrogUI's checker looks each file up exactly as spelled: on a case-sensitive card "wil.scr" does not find "wil.SCR" and
    the launcher would refuse to start. Every name in run.sh, config.json and FILE-LIST.txt must exist in the data folder with
    exactly this case (a directory listing, not a lookup: the host's mount may ignore case)."""
    def exact(rel):
        cur = "/gamedata"
        for comp in rel.split("/"):
            if comp not in os.listdir(cur):
                return False
            cur = os.path.join(cur, comp)
        return True

    pkg = os.path.dirname(RUNSH)
    names = {"run.sh": re.findall(r"gamedata/data/([^\s\";]+)", open(RUNSH).read())}
    cfg = os.path.join(pkg, "config.json")
    if os.path.exists(cfg):
        names["config.json"] = [i.split("gamedata/data/", 1)[1] for g in json.load(open(cfg))["required_file_sets"] for i in g]
    lst = os.path.join(pkg, "gamedata", "FILE-LIST.txt")
    if os.path.exists(lst):
        names["FILE-LIST.txt"] = [m.group(1) for m in (re.match(r"\s*\d+\s+gamedata/data/(\S+)", l) for l in open(lst)) if m]
    for where, lst_ in names.items():
        wrong = [n for n in lst_ if not exact(n)]
        need(not wrong, "%s: not spelled as in the data folder: %s" % (where, ", ".join(wrong)))
    need(len(names["run.sh"]) >= 42, "run.sh checks only %d files" % len(names["run.sh"]))


def main():
    setup()
    failed = 0
    for t in TESTS:
        kill_leftovers()
        setup()
        t0 = time.time()
        try:
            t()
            print("PASS %s (%.0f s)" % (t.__name__, time.time() - t0), flush=True)
        except AssertionError as ex:
            failed += 1
            print("FAIL %s: %s" % (t.__name__, ex), flush=True)
    print("%d test(s), %d failed" % (len(TESTS), failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
