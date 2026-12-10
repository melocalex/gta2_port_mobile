#!/usr/bin/env python3
# Regression tests for bugs found in v0.1.0-experimental. Runs INSIDE the gta2-port-build container (python3, qemu-user),
# started by tests/regress_test.sh:   GTA2_DATA=/path/to/your/data sh tests/regress_test.sh [path/to/gta2.mipsel] [test ...]
#
# Needs YOUR copy of the game data (mounted read-only at /gamedata). Every test builds a fresh game root in /dev/shm
# (data/ = symlink to /gamedata, player/ = empty or damaged on purpose) and runs the binary headless under qemu with a
# deterministic clock (GTA2PORT_FAKECLOCK=30) and scripted pad input. Results are judged on the game's own state
# (`DEV:state` lines, the exit code, the log), not on pictures, except where a picture must stay unchanged.
# Prints one PASS/FAIL/SKIP line per test and exits non-zero when a test failed. The same file runs against the old
# release binary: a test that checks a fixed bug FAILs there.
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time

BIN = os.environ.get("BIN", "/p/gta2.mipsel")
DATA = "/gamedata"
WORK = "/dev/shm/regress"
QEMU = ["qemu-mipsel-static", "-cpu", "74Kf", "-L", "/usr/mipsel-linux-gnu"]


class Result:
    def __init__(self, rc, timeout, log, secs, shots):
        self.rc, self.timeout, self.log, self.secs, self.shots = rc, timeout, log, secs, shots

    def states(self):
        """[(frame, True if the player exists)] from the DEV:state lines"""
        out = []
        for m in re.finditer(r"\[state\] frame (\d+): (no player yet|x=)", self.log):
            out.append((int(m.group(1)), m.group(2) == "x="))
        return out

    def state_at(self, frame):
        for f, alive in self.states():
            if f == frame:
                return alive
        return None

    def speed_at(self, frame):
        m = re.search(r"\[state\] frame %d: .* speed=([-0-9.]+)" % frame, self.log)
        return float(m.group(1)) if m else None

    def done_frames(self):
        m = re.search(r"\[done\] (\d+) frames presented", self.log)
        return int(m.group(1)) if m else None

    def shot_md5(self, frame):
        return self.shots.get(frame)


def make_root(name, player=None):
    root = os.path.join(WORK, name)
    shutil.rmtree(root, ignore_errors=True)
    os.makedirs(root)
    os.symlink(DATA, root + "/data")
    os.makedirs(root + "/player")
    if player:
        for fn, data in player.items():
            with open(root + "/player/" + fn, "wb") as f:
                f.write(data)
    return root


def make_data_root(name, replace, player=None):
    """A game root whose data/ is a tree of symlinks into the real data, except the files in `replace` ({"keyboard/eng_kb.cfg": bytes}):
    those are real files with the given content. Lookups are case-insensitive, as in the game."""
    root = make_root(name, player)
    os.unlink(root + "/data")
    want = {k.lower(): v for k, v in replace.items()}

    def build(src, dst, rel):
        os.makedirs(dst, exist_ok=True)
        for entry in sorted(os.listdir(src)):
            r = (rel + "/" + entry.lower()) if rel else entry.lower()
            if r in want:
                with open(os.path.join(dst, entry), "wb") as f:
                    f.write(want[r])
            elif any(k.startswith(r + "/") for k in want):
                build(os.path.join(src, entry), os.path.join(dst, entry), r)
            else:
                os.symlink(os.path.join(src, entry), os.path.join(dst, entry))

    build(DATA, root + "/data", "")
    return root


def run(name, frames=300, script=None, keyscript=None, district=None, shots=(), env=None, root=None, limit=240, padkeys=True,
        binary=None):
    root = root or make_root(name)
    e = dict(os.environ)
    e.update({"GTA2PORT_FAKECLOCK": "30", "SDL_VIDEODRIVER": "dummy", "GTA2PORT_FRAMES": str(frames),
              "GTA2PORT_OUT": WORK + "/shots_" + name})
    if padkeys:
        e["GTA2PORT_PADKEYS"] = "1"
    if script:
        e["GTA2PORT_SCRIPT"] = script
    if keyscript:
        e["GTA2PORT_KEYSCRIPT"] = keyscript
        e["GTA2PORT_LOGKEYS"] = "1"
    if district:
        e["GTA2PORT_DISTRICT"] = district
    if shots:
        e["GTA2PORT_SHOT"] = ",".join(str(s) for s in shots)
    if env:
        e.update(env)
    shutil.rmtree(e["GTA2PORT_OUT"], ignore_errors=True)
    t0 = time.time()
    try:
        p = subprocess.run(QEMU + [binary or BIN, root], env=e, capture_output=True, text=True, errors="replace", timeout=limit,
                           stdin=subprocess.DEVNULL)
        rc, to, log = p.returncode, False, p.stderr + p.stdout
    except subprocess.TimeoutExpired as ex:
        rc, to = None, True
        log = ex.stderr.decode(errors="replace") if isinstance(ex.stderr, bytes) else (ex.stderr or "")
    sh = {}
    d = e["GTA2PORT_OUT"]
    if os.path.isdir(d):
        for fn in os.listdir(d):
            m = re.match(r"frame_(\d+)\.bmp", fn)
            if m:
                sh[int(m.group(1))] = hashlib.md5(open(os.path.join(d, fn), "rb").read()).hexdigest()
    return Result(rc, to, log, time.time() - t0, sh)


# ---------------------------------------------------------------------------------------------------------- tests
TESTS = []


def test(fn):
    TESTS.append(fn)
    return fn


class Skip(Exception):
    pass


def need(cond, msg):
    if not cond:
        raise AssertionError(msg)


@test
def f1_select_then_play():
    """Select (back) then Play must start the game: the menu keys are not replayed inside the level ("PLAYER QUIT!")."""
    r = run("f1", frames=340, script="60:A:tap,80:SELECT:tap,100:A:tap,120:A:tap,200:DEV:state,260:DEV:state,320:DEV:state")
    need(not r.timeout, "timeout")
    for f in (200, 260, 320):
        need(r.state_at(f) is True, "frame %d: no player (the game was left again: results page / quit prompt)" % f)


@test
def f2_quit_prompt_stays_on_results():
    """Enter -> "Is that it?" -> A in the front-end flow: the results page stays; BACK TO MAIN MENU leads to the menu and
    a second game can be started (the Return that confirmed the quit must not also press REPLAY PREVIOUS AREA)."""
    s = ("60:A:tap,100:A:tap,140:A:tap,240:DEV:state,250:SELECT:tap,270:A:tap,300:DEV:state,360:DEV:state,420:DEV:state,"
         "430:DPAD_DOWN:tap,450:A:tap,520:A:tap,600:A:tap,700:DEV:state")
    r = run("f2", frames=720, script=s, shots=(300, 420))
    need(not r.timeout, "timeout")
    need(r.state_at(240) is True, "the game did not start (frame 240)")
    for f in (300, 360, 420):
        need(r.state_at(f) is False, "frame %d: the game is running again (quit plus instant replay)" % f)
    need(r.shot_md5(300) and r.shot_md5(300) == r.shot_md5(420), "the results page changed between frame 300 and 420")
    need(r.state_at(700) is True, "BACK TO MAIN MENU -> Play -> Start did not lead into a new game (frame 700)")
    left = [f for f in os.listdir(os.path.join(WORK, "f2", "player")) if f.endswith(".tmp")]
    need(not left, "temporary save files left behind: %s" % left)


@test
def f3_options_is_not_fatal():
    """OPTIONS used to end the program with Fatal Error 126 (ShellExecute of GTA2 Manager.EXE failed)."""
    r = run("f3", frames=320, script="60:DPAD_DOWN:tap,80:A:tap,120:DPAD_UP:tap,140:A:tap,180:A:tap,220:A:tap,300:DEV:state")
    need(not r.timeout, "timeout")
    need("Fatal Error" not in r.log, "Fatal Error in the log: " + (re.findall(r"Fatal Error.*", r.log) or [""])[0])
    need(r.rc == 0, "exit code %s" % r.rc)
    need(r.done_frames() == 320, "the run ended early (%s frames)" % r.done_frames())
    need(r.state_at(300) is True, "the menu did not work after OPTIONS (Play did not start a game)")
    r = run("f3b", frames=300, script="60:DPAD_DOWN:tap,80:A:tap,120:DPAD_DOWN:tap,140:A:tap")  # OPTIONS, then QUIT (credits)
    need(r.rc == 0 and "Fatal Error" not in r.log, "OPTIONS then QUIT: exit code %s" % r.rc)


@test
def f4_l2_does_not_leave_handbrake_stuck():
    """L2 was bound to Left Alt: while it was held the engine swallowed the key-up of X (handbrake), which then stayed set."""
    head = "20:DEV:roadtest/10/20,45:DEV:spawncar/10/1/0/0,60:A:tap,90:X:down"
    tail = "120:DPAD_UP:down,230:DEV:state"
    ctl = run("f4ctl", frames=240, district="wil", script="%s,105:X:up,%s" % (head, tail))
    l2 = run("f4l2", frames=240, district="wil", script="%s,100:L2:down,105:X:up,110:L2:up,%s" % (head, tail))
    c, s = ctl.speed_at(230), l2.speed_at(230)
    need(c is not None and c > 0.1, "control run does not drive (speed %s)" % c)
    need(s is not None and s > 0.8 * c, "with L2 the car does not accelerate (speed %s, control %s): handbrake stuck" % (s, c))


@test
def dev_spawncar_refuses_models_that_crash():
    """DEV:spawncar on a placeholder model or a train crashed the game (a test aid, but a crash hides what a test is after)."""
    bad = [9, 15, 20, 43, 87, 88, 200, 6, 59, 60, 61]
    script = ",".join("%d:DEV:spawncar/%d/2/0/0" % (40 + 4 * i, m) for i, m in enumerate(bad))
    script += ",120:DEV:spawncar/10/2/0/0,140:DEV:state"
    r = run("spawn", frames=160, district="wil", script=script)
    need("[crash]" not in r.log, "crash: " + (re.findall(r"\[crash\].*", r.log) or [""])[0][:100])
    need(r.rc == 0 and r.done_frames() == 160, "exit code %s, %s frames" % (r.rc, r.done_frames()))
    need(r.log.count("refused") == len(bad), "%d of %d models refused" % (r.log.count("refused"), len(bad)))
    need("spawncar model 10 at +(2,0) -> 1" in r.log, "a normal model (10) was not spawned")


PLAYER_FILES = ["plyslot%d.dat" % i for i in range(8)] + ["hiscores.hsc"]
FULL_SIZE = {"hiscores.hsc": 3264}


def pristine_saves():
    """The save files a first start writes (cached in WORK): {name: bytes}"""
    cache = WORK + "/pristine_saves"
    if not os.path.isdir(cache):
        r = run("pristine", frames=40)
        need(r.rc == 0, "cannot make the reference save files: exit code %s" % r.rc)
        shutil.copytree(WORK + "/pristine/player", cache)
    return {fn: open(os.path.join(cache, fn), "rb").read() for fn in PLAYER_FILES}


@test
def saves_short_files_are_set_aside_not_fatal():
    """A zero-length or half-length save (battery death, card pulled) made every later start end with Fatal Error 15."""
    good = pristine_saves()
    need(len(good["plyslot0.dat"]) == 126 and len(good["hiscores.hsc"]) == 3264, "unexpected save file sizes")
    for fn in ("plyslot3.dat", "hiscores.hsc"):
        for what, cut in (("zero", 0), ("half", len(good[fn]) // 2)):
            saves = dict(good)
            saves[fn] = good[fn][:cut]
            saves["plyslot1.dat.tmp"] = b"left behind by an interrupted write"
            r = run("short_%s_%s" % (fn.split(".")[0], what), frames=40, root=make_root("short_%s_%s" % (fn.split(".")[0], what), saves))
            tag = "%s %s" % (what, fn)
            need("Fatal Error" not in r.log and r.rc == 0 and r.done_frames() == 40,
                 "%s: exit code %s: %s" % (tag, r.rc, (re.findall(r"Fatal Error.*", r.log) or ["no [done] line"])[0]))
            pdir = os.path.join(WORK, "short_%s_%s" % (fn.split(".")[0], what), "player")
            need(os.path.getsize(os.path.join(pdir, fn)) == len(good[fn]), "%s: no complete %s was made" % (tag, fn))
            need(os.path.exists(os.path.join(pdir, fn + ".bad")), "%s: the short file was not kept as %s.bad" % (tag, fn))
            need(r.log.count("moved aside") == 1, "%s: expected one log line about it" % tag)
            need(not os.path.exists(os.path.join(pdir, "plyslot1.dat.tmp")), "%s: a temporary file of an interrupted write was left" % tag)
            need(all(not f.endswith(".tmp") for f in os.listdir(pdir)), "%s: the game left a .tmp file behind" % tag)


def small_dirs_available():
    return os.path.isdir("/small") and os.path.isdir("/rodir")


@test
def saves_full_disk_leaves_no_broken_file():
    """A full card in the middle of a save left a short file (and then every start failed). Needs the tmpfs mounts of regress_test.sh."""
    if not small_dirs_available():
        raise Skip("no /small and /rodir mounts (run through tests/regress_test.sh)")
    for dirname in ("player", "Player"):  # the save folder may be spelled either way on a card; both must be written atomically
        for f in os.listdir("/small"):
            os.unlink("/small/" + f)
        with open("/small/fill.bin", "wb") as f:  # leaves room for about 5 of the 9 save files (tmpfs: one 4 KiB page each)
            f.write(b"\0" * (28 * 1024))
        tag = "fulldisk_" + dirname
        root = make_root(tag)
        shutil.rmtree(root + "/player")
        os.symlink("/small", root + "/" + dirname)
        r = run(tag, frames=40, root=root, limit=60)
        need(r.rc not in (0, None), "%s/: the first start should fail (no room), it exited with %s" % (dirname, r.rc))
        need("No space left" in r.log, "%s/: no 'No space left' line in the log" % dirname)
        for fn in os.listdir("/small"):
            full = FULL_SIZE.get(fn, 126)
            need(fn == "fill.bin" or os.path.getsize("/small/" + fn) == full,
                 "%s/: %s is %d bytes: a broken save was left behind" % (dirname, fn, os.path.getsize("/small/" + fn)))
        os.unlink("/small/fill.bin")  # the user frees space: the next start must work
        r = run(tag + "2", frames=40, root=root, limit=60)
        need(r.rc == 0 and r.done_frames() == 40, "%s/: after freeing space the game still does not start: exit code %s: %s"
             % (dirname, r.rc, (re.findall(r"Fatal Error.*", r.log) or [""])[0]))


@test
def saves_read_only_player_dir_is_named():
    """player/ that cannot be written: the log must say so (the engine only prints 'Install Next freeloader episode')."""
    if not small_dirs_available():
        raise Skip("no /small and /rodir mounts (run through tests/regress_test.sh)")
    root = make_root("rodir")
    shutil.rmtree(root + "/player")
    os.symlink("/rodir", root + "/player")
    r = run("rodir", frames=40, root=root, limit=60)
    need(r.rc not in (0, None), "exit code %s" % r.rc)
    need(re.search(r"cannot write player/\S+: Read-only file system", r.log), "no 'cannot write player/...: Read-only file system' line in the log")


@test
def keyboard_cfg_empty_or_short_stops_with_a_message():
    """An empty or cut-off keyboard/ENG_KB.cfg made the start-up loop for ever (and smash the stack); SIGTERM did not stop it."""
    orig = open(os.path.join(DATA, "Keyboard", "ENG_KB.cfg"), "rb").read()
    for what, cut in (("empty", 0), ("half", len(orig) // 2)):
        root = make_data_root("kb_" + what, {"keyboard/eng_kb.cfg": orig[:cut]})
        r = run("kb_" + what, frames=40, root=root, limit=25)
        need(not r.timeout, "%s ENG_KB.cfg: still running after 25 s (the start-up loop)" % what)
        wanted = "empty data file" if what == "empty" else "ends too early"  # an empty file is caught when it is opened, a cut-off one when it is read
        need(r.rc not in (0, None) and wanted in r.log, "%s ENG_KB.cfg: exit code %s, no message that names the file" % (what, r.rc))
        need("eng_kb.cfg" in r.log.lower(), "%s ENG_KB.cfg: the message does not name the file" % what)


@test
def damaged_picture_header_does_not_crash():
    """One flipped byte in the header of a front-end picture (the width) sent gbh_LoadImage past the end of its buffer."""
    tga = bytearray(open(os.path.join(DATA, "frontend", "1_Options.tga"), "rb").read())
    # (the picture is 278x480 with 26 spare bytes at the end: a wider picture or a longer id does not fit; a lower height does)
    for what, byte, rejected in (("width", 12, True), ("idlen", 0, True), ("height", 14, False)):
        bad = bytearray(tga)
        bad[byte] ^= 0xFF
        root = make_data_root("tga_" + what, {"frontend/1_options.tga": bytes(bad)})
        r = run("tga_" + what, frames=100, root=root, limit=60)
        need("[crash]" not in r.log and not r.timeout, "flipped %s byte: crashed or hung (exit code %s)" % (what, r.rc))
        need(r.rc == 0 and r.done_frames() == 100, "flipped %s byte: exit code %s" % (what, r.rc))
        need(("picture rejected" in r.log) == rejected, "flipped %s byte: the damaged picture was %sreported" % (what, "not " if rejected else ""))


def real_data_path(rel):
    """the path of a data file below /gamedata, found without regard to case (the copy may spell it differently)"""
    cur = DATA
    for comp in rel.split("/"):
        cur = os.path.join(cur, next(e for e in os.listdir(cur) if e.lower() == comp.lower()))
    return cur


# (what, file under data/, district to boot straight into, None for the front end with Play, "idle" for the front end left alone)
EMPTY_FILES = [
    ("sequence file", "test1.seq", None), ("keyboard table", "keyboard/eng_kb.cfg", None), ("text", "e.gxt", None),
    ("front-end picture", "frontend/1_options.tga", None), ("front-end style", "fstyle.sty", None), ("car data", "nyc.gci", None),
    ("demo replay (opened when the menu has been idle for a while)", "attract/attr1.rep", "idle"), ("style", "wil.sty", "wil"), ("map", "wil.gmp", "wil"), ("script", "wil.scr", "wil"),
    ("mission script", "wil/wil_end.scr", "wil"),
]
FE_FLOW = "60:A:tap,100:A:tap,140:A:tap"


@test
def empty_data_file_stops_with_a_message():
    """A copy to the card that was cut off leaves empty files. The engine looped for ever on an empty keyboard file and on an
    empty test1.seq (v0.1.0 ended with Fatal Error 15 on the latter by chance). Each must end at once with a message naming the file."""
    for boot in (None, "wil"):  # the controls: the same files, intact, copied instead of linked, must start normally
        rel = "test1.seq" if boot is None else "wil.sty"
        root = make_data_root("empty_control_%s" % boot, {rel: open(real_data_path(rel), "rb").read()})
        r = run("empty_control_%s" % boot, frames=200, script=FE_FLOW if boot is None else None, district=boot, root=root, limit=60)
        need(r.rc == 0 and r.done_frames() == 200, "control (%s intact): exit code %s" % (rel, r.rc))
    for what, rel, boot in EMPTY_FILES:
        tag = "empty_" + rel.replace("/", "_")
        root = make_data_root(tag, {rel: b""})
        idle = boot == "idle"
        r = run(tag, frames=2200 if idle else 200, script=FE_FLOW if boot is None else None, district=None if idle else boot, root=root, limit=60 if idle else 20)
        need(not r.timeout, "empty %s (%s): still running after the time limit (an endless loop)" % (what, rel))
        need(r.rc == 26, "empty %s (%s): exit code %s, not 26" % (what, rel, r.rc))
        need("empty data file" in r.log and os.path.basename(rel).lower() in r.log.lower(),
             "empty %s (%s): no message that names the file" % (what, rel))


@test
def stage_list_without_a_main_block_stops_with_a_message():
    """test1.seq with blank lines or all NUL bytes (the right size, no content: what a power loss can leave) is accepted by the
    engine, which then searches for an unlocked stage for ever."""
    for what, content in (("blank lines", b"\n\n\n"), ("spaces", b"   \r\n  \r\n"), ("NUL bytes", b"\0" * 1418)):
        root = make_data_root("seqblank", {"test1.seq": content})
        r = run("seqblank", frames=200, script=FE_FLOW, root=root, limit=20)
        need(not r.timeout, "test1.seq of %s: still running after 20 s (an endless loop)" % what)
        need(r.rc == 26 and "no stage list" in r.log, "test1.seq of %s: exit code %s, no message" % (what, r.rc))


@test
def crash_handler_reports_once_and_exits_139():
    """A real crash (a truncated nyc.gci sends the engine's fatal-error path into a NULL pointer): the handler must print one
    [crash] line and a backtrace and leave with 139, promptly, without recursing. (Not a test of the fix for a crash inside
    the handler, which needs a damaged heap; it checks that the handler path still works after the changes to it.)"""
    orig = open(os.path.join(DATA, "nyc.gci"), "rb").read()
    root = make_data_root("crash", {"nyc.gci": orig[:len(orig) // 2]})
    r = run("crash", frames=60, root=root, district="wil", limit=60)
    need(not r.timeout, "the crash handler did not return")
    need(r.rc == 139, "exit code %s" % r.rc)
    need(r.log.count("[crash] signal") == 1, "%d '[crash] signal' lines" % r.log.count("[crash] signal"))
    need("[crash] backtrace:" in r.log, "no backtrace line")


def run_signalled(name, sig, after=8, wait=20, env=None, live=False):
    """Starts a real-time district run, sends `sig` to the process after `after` seconds; returns (rc, log, seconds the exit took).
    live=True: live mode (frames on stdout, pad events on stdin); the reader of stdout goes away instead of a signal."""
    import signal as sg
    root = make_root(name)
    e = dict(os.environ)
    e.update({"SDL_VIDEODRIVER": "dummy", "GTA2PORT_DISTRICT": "wil"})
    if live:
        e["GTA2PORT_LIVE"] = "1"
    if env:
        e.update(env)
    p = subprocess.Popen(QEMU + [BIN, root], env=e, stdin=subprocess.PIPE if live else subprocess.DEVNULL,
                         stdout=subprocess.PIPE if live else subprocess.DEVNULL, stderr=subprocess.PIPE, text=False)
    time.sleep(after)
    if p.poll() is not None:
        return p.returncode, p.stderr.read().decode(errors="replace"), -1.0
    t0 = time.time()
    if live:
        p.stdout.read(1000)  # frames are flowing
        p.stdout.close()     # the viewer dies: the next frame write meets a broken pipe (p.stdin stays open)
    else:
        p.send_signal(getattr(sg, sig))
    try:
        rc = p.wait(timeout=wait)
    except subprocess.TimeoutExpired:
        p.kill()
        rc = None
    return rc, p.stderr.read().decode(errors="replace"), time.time() - t0


@test
def sighup_ends_the_run_cleanly():
    """SIGHUP killed the process on the spot (no SDL_Quit, no log line); it now leaves like on SIGTERM."""
    rc, log, secs = run_signalled("sighup", "SIGHUP")
    need(rc == 0 and "[done]" in log, "exit code %s after SIGHUP, [done] line: %s" % (rc, "[done]" in log))


@test
def sigterm_ends_the_run_cleanly():
    rc, log, secs = run_signalled("sigterm", "SIGTERM")
    need(rc == 0 and "[done]" in log, "exit code %s after SIGTERM, [done] line: %s" % (rc, "[done]" in log))


@test
def live_viewer_death_is_not_a_crash():
    """Live mode: when the reader of the frames dies, the next write used to kill the game with SIGPIPE."""
    rc, log, secs = run_signalled("sigpipe", None, live=True)
    need(rc == 0 and "[done]" in log, "exit code %s after the viewer went away, [done] line: %s" % (rc, "[done]" in log))


def keyscript_supported():
    r = run("keyprobe", frames=70, keyscript="20:x:tap")
    return "[keyscript]" in r.log


@test
def keyscript_select_start_quits_through_the_real_key_path():
    """GTA2PORT_KEYSCRIPT pushes real SDL key events: Right Shift + Return (Select + Start) held 15 frames quit; shorter does not."""
    if not keyscript_supported():
        raise Skip("this binary has no GTA2PORT_KEYSCRIPT")
    r = run("combo", frames=600, keyscript="100:rshift:down,100:return:down")
    need(r.rc == 0 and r.done_frames() is not None and 100 < r.done_frames() < 140, "did not quit after the combo (%s frames)" % r.done_frames())
    r = run("combo_short", frames=200, keyscript="100:rshift:down,100:return:down,108:rshift:up,108:return:up")
    need(r.done_frames() == 200, "quit although the combo was released after 8 frames")


@test
def keyscript_real_escape_is_ignored_under_padkeys():
    """A real Esc key must not quit while the pad layer is on (Select + Start is the quit path)."""
    if not keyscript_supported():
        raise Skip("this binary has no GTA2PORT_KEYSCRIPT")
    r = run("esc", frames=200, keyscript="100:escape:tap")
    need(r.done_frames() == 200, "the port quit on a real Escape key (%s frames)" % r.done_frames())


def main():
    names = sys.argv[1:]
    todo = [t for t in TESTS if not names or any(n in t.__name__ for n in names)]
    os.makedirs(WORK, exist_ok=True)
    failed = 0
    for t in todo:
        t0 = time.time()
        try:
            t()
            print("PASS %s (%.0f s)" % (t.__name__, time.time() - t0), flush=True)
        except Skip as ex:
            print("SKIP %s: %s" % (t.__name__, ex), flush=True)
        except AssertionError as ex:
            failed += 1
            print("FAIL %s: %s" % (t.__name__, ex), flush=True)
    print("%d test(s), %d failed" % (len(todo), failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
