"""Two copies of the game on this PC, one hosting with mods and one joining without: do the mods get across, and does
the round start whatever goes wrong with them? Needs the editor build.

    python unreal/tests/online_mods.py --course Majestic_Springs_Golf_Club --mod "Majestic Springs" [test ...]

The course and the mod (one with models on that course) are copied from Documents/OpenTeeGolf first. Each copy of the
game has its own settings, courses and mods, so nothing of the player's is read again or written. --view "X Y Z ..."
is an OTG.Round.LookAt for the pictures that `see` takes. Between the two is a relay, for hosts and guests that are
older, broken or up to something.
"""
import argparse, hashlib, json, os, re, shutil, socket, struct, subprocess, tempfile, threading, time, zlib
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1] / "OpenTeeGolf"
EDITOR = Path("C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe")
MINE = Path.home() / "Documents" / "OpenTeeGolf"
WORK = Path(tempfile.gettempdir()) / "bigsplash-onlinemods"
PORT = 7911
TAG = ""
bad = []


def check(what, ok, why=""):
    print(("PASS  " if ok else "FAIL  ") + what, "" if ok else f"- {why}", flush=True)
    if not ok:
        bad.append(what)


def hashes(folder):
    return {p.relative_to(folder).as_posix(): hashlib.sha1(p.read_bytes()).hexdigest() for p in Path(folder).rglob("*") if p.is_file()}


class Relay:
    """Passes the messages between a guest and the host, each through its side's function (None: dropped)."""

    def __init__(self, port, to, host=lambda k, b: (k, b), guest=lambda k, b: (k, b)):
        self.s = socket.create_server(("127.0.0.1", port))
        self.mods = 0
        self.want = []
        threading.Thread(target=self.run, args=(to, host, guest), daemon=True).start()

    def run(self, to, host, guest):
        while True:
            try:
                a, _ = self.s.accept()
            except OSError:
                return
            b = socket.create_connection(("127.0.0.1", to))
            threading.Thread(target=self.side, args=(b, a, host, True), daemon=True).start()
            threading.Thread(target=self.side, args=(a, b, guest, False), daemon=True).start()

    def side(self, src, dst, change, from_host):
        f = src.makefile("rb")
        try:
            while len(h := f.read(4)) == 4:
                body = f.read(struct.unpack("<I", h)[0])
                kind, rest = body[0], body[1:]
                if from_host and kind == 3:
                    self.mods += len(rest) - 12
                if not from_host and kind == 1 and json.loads(rest).get("t") == "wantMods":
                    self.want.append(len(json.loads(rest)["files"]))
                out = change(kind, rest)
                if out:
                    dst.sendall(struct.pack("<I", len(out[1]) + 1) + bytes([out[0]]) + out[1])
        except (OSError, ConnectionError):
            pass
        for s in (src, dst):
            try:
                s.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

    def close(self):
        self.s.close()


def edit(fn):
    """A message changed as JSON, the rest as it is."""
    def change(kind, rest):
        if kind != 1:
            return kind, rest
        m = json.loads(rest)
        fn(m)
        return kind, json.dumps(m).encode()
    return change


class Game:
    def __init__(self, who, run, extra, see=None):
        self.dir = WORK / who
        self.log = WORK / f"{run}-{who}.log"
        self.log.unlink(missing_ok=True)
        cmd = [EDITOR, PROJECT / "OpenTeeGolf.uproject", "-game", f"-saveddirsuffix=NetMods{TAG}{who}", f"-GameUserSettingsINI={self.dir / 'settings.ini'}",
               f"-courses={self.dir / 'Courses'}", f"-coursesources={self.dir / 'Sources'}", f"-modsdir={self.dir / 'Mods'}", "-onlinebackup=none", "-addons=online,backup,editor",
               "-unattended", "-nocrashreports", "-nosplash", "-nosound", "-noupdate", "-nocards", "-norouter", "-publicip=127.0.0.1", f"-netname={who}", f"-abslog={self.log}", *extra]
        cmd += ["-RenderOffscreen", "-windowed", "-ForceRes", "-ResX=1600", "-ResY=900"] if see else ["-RenderOffscreen", "-windowed", "-ForceRes", "-ResX=320", "-ResY=180"]   # (the menu's own timers need something drawn)
        self.p = subprocess.Popen([str(c) for c in cmd], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def text(self):
        return self.log.read_text(encoding="utf-8-sig", errors="replace") if self.log.exists() else ""

    def wait(self, words, secs):
        end = time.time() + secs
        while time.time() < end:
            if m := re.search(words, self.text()):
                return m
            if self.p.poll() is not None:
                return re.search(words, self.text())
            time.sleep(0.5)
        return None

    def close(self):
        if self.p.poll() is None:
            subprocess.run(["taskkill", "/pid", str(self.p.pid), "/t", "/f"], capture_output=True)
        self.p.wait(30)


def setup(args):
    shutil.rmtree(WORK, ignore_errors=True)
    for who in ("Host", "Guest"):
        for d in ("Courses", "Sources", "Mods"):
            (WORK / who / d).mkdir(parents=True)
    shutil.copytree(MINE / "Courses" / args.course, WORK / "Host" / "Courses" / args.course)
    shutil.copytree(MINE / "Mods" / args.mod, WORK / "Host" / "Mods" / args.mod)


def pair(args, run, host=None, guest=None, extra=(), see=None, wait_start=True, before_guest=None, secs=150):
    """The host, then the guest through the relay; back once the round starts. Both closed by the caller."""
    global PORT
    PORT += 2
    relay = Relay(PORT + 1, PORT, **{k: v for k, v in (("host", host), ("guest", guest)) if v})
    h = Game("Host", run, ["-nethost", f"-netport={PORT}", f"-netcourse={args.course}", "-netstart=2", *(see or [])], see)
    g = None
    try:
        if not h.wait("The course to share", secs):
            raise SystemExit(f"The host didn't get going: {h.log}")
        if before_guest:
            before_guest()
        g = Game("Guest", run, [f"-netjoin=127.0.0.1:{PORT + 1}", *extra, *(see or [])], see)
        ok = g.wait("The round starts", secs) if wait_start else True
        check(f"{run}: the round starts", bool(ok), f"see {g.log} and {h.log}")
        if ok and wait_start:
            g.wait("mod\\(s\\) from this course's host|Opening ", 30)
            time.sleep(1)
    finally:
        if not see:
            for x in (g, h):
                if x:
                    x.close()
        relay.close()
    return h, g, relay


def received(args):
    d = WORK / "Guest" / "Mods received"
    if not d.exists():
        return {}
    return {k.split("/", 1)[1]: v for k, v in hashes(d).items()}


def clean(own=False):
    shutil.rmtree(WORK / "Guest" / "Mods received", ignore_errors=True)
    if not own:
        shutil.rmtree(WORK / "Guest" / "Mods", ignore_errors=True)
        (WORK / "Guest" / "Mods").mkdir()


def sent(args):
    return {f"{args.mod}/{k}": v for k, v in hashes(WORK / "Host" / "Mods" / args.mod).items()}


# ------------------------------------------------------------------ the tests

def t_first(args):
    clean()
    h, g, r = pair(args, "first")
    got, want = received(args), sent(args)
    check("first: what came is the host's, byte for byte", got and all(want.get(k) == v for k, v in got.items()), str(set(got.items()) - set(want.items())))
    print(f"      {len(got)} of the mod's {len(want)} files, {r.mods / 1048576:.1f} MB sent")
    check("first: used in the round, before the player's own", "from this course's host, used first" in g.text())
    h, g, r = pair(args, "again")
    check("again: nothing is sent twice", r.mods == 0 and not r.want and "The host's mods: here" in g.text(), f"{r.mods} bytes, asked for {r.want}")


def t_library(args):
    """The host's course came with its mods (otg::mods::LibraryFor), and they have none of their own: passed on as theirs would be."""
    clean()
    want, mods = sent(args), WORK / "Host" / "Mods" / args.mod
    came = WORK / "Host" / "Mods received" / f"{args.course[:60]}_{zlib.crc32(args.course.encode()):08x}_library" / args.mod
    came.parent.mkdir(parents=True)
    shutil.move(mods, came)
    try:
        h, g, r = pair(args, "library")
        got = received(args)
        check("library: what came with the host's course goes on to the guest", got and all(want.get(k) == v for k, v in got.items()), f"{len(got)} files, {r.mods} bytes")
    finally:
        shutil.move(came, mods)
        shutil.rmtree(came.parent)


def t_changed(args):
    clean()
    pair(args, "changed-before")
    model = next((WORK / "Host" / "Mods" / args.mod / "objects").glob("*.glb"))
    was = model.read_bytes()
    # (a byte of its vertices, the last in the file)
    model.write_bytes(was[:-1] + bytes([was[-1] ^ 1]))
    try:
        h, g, r = pair(args, "changed")
        check("changed: only the one that changed is sent", r.want == [1] and r.mods == len(was), f"asked for {r.want}, {r.mods} bytes")
        check("changed: and it's the new one", received(args).get(f"{args.mod}/objects/{model.name}") == hashlib.sha1(model.read_bytes()).hexdigest())
    finally:
        model.write_bytes(was)


def t_own(args):
    clean()
    mine = WORK / "Guest" / "Mods" / args.mod
    models = sorted((WORK / "Host" / "Mods" / args.mod / "objects").glob("*.glb"))
    (mine / "objects").mkdir(parents=True)
    shutil.copyfile(models[0], mine / "objects" / models[1].name)   # (the same name, another model)
    (mine / "mod.json").write_text('{"name": "Mine"}')
    was = hashes(mine)
    h, g, r = pair(args, "own")
    check("own: the player's mod of the same name isn't changed", hashes(mine) == was)
    check("own: the host's is beside it", received(args).get(f"{args.mod}/objects/{models[1].name}") == hashlib.sha1(models[1].read_bytes()).hexdigest())
    clean()


def t_without(args):
    clean()
    for run, extra in (("never", ["-netmods=never"]), ("declined", ["-netmods=ask", "-netmodschoice=without"])):
        h, g, r = pair(args, run, extra=extra)
        check(f"{run}: nothing is sent or kept", r.mods == 0 and not received(args), f"{r.mods} bytes")
        check(f"{run}: and it says so", "The host's mods: going without" in g.text())
    h, g, r = pair(args, "accepted", extra=["-netmods=ask", "-netmodschoice=get"])
    check("accepted: they come", r.mods > 0 and len(received(args)) > 0)


def t_broken(args):
    # (a file changed on the host's computer after it was looked at: one gone, one the same size)
    clean()
    objects = WORK / "Host" / "Mods" / args.mod / "objects"
    keep = WORK / "keep"
    shutil.rmtree(keep, ignore_errors=True)
    shutil.copytree(objects, keep)
    models = sorted(objects.glob("*.glb"))

    def harm():
        models[0].unlink()
        b = models[1].read_bytes()
        models[1].write_bytes(b[:-1] + bytes([b[-1] ^ 1]))
    try:
        h, g, r = pair(args, "broken", before_guest=harm)
    finally:
        shutil.rmtree(objects)
        shutil.copytree(keep, objects)
    got = received(args)
    check("broken: the two are left out", not any(f"{args.mod}/objects/{m.name}" in got for m in models[:2]) and len(got) > 0, str(list(got)))
    check("broken: and it says so", "some are here" in g.text())


def t_stalled(args):
    clean()
    h, g, r = pair(args, "stalled", host=lambda k, b: None if k == 3 else (k, b))
    check("stalled: gives up on them after a while", "stopped sending them" in g.text())


def t_hostile(args):
    clean()

    def welcome(files):
        def fn(m):
            if "mods" in m and m.get("t") == "welcome":
                m["mods"] = files(m["mods"])
        return edit(fn)
    good = {"s": 10, "h": "0" * 40}
    lists = {
        "escaping": lambda l: l + [dict(good, p="M/../../../evil.glb")],
        "program": lambda l: l + [dict(good, p="M/objects/evil.exe")],
        "huge": lambda l: l + [dict(good, p="M/objects/a.glb", s=10 ** 12)],
        "nonsense": lambda l: [1, "x", None, {"p": 5}],
    }
    for name, files in lists.items():
        h, g, r = pair(args, name, host=welcome(files))
        check(f"{name}: the list is turned down whole", r.mods == 0 and not r.want and not received(args) and "going without" in g.text(), f"{r.mods} bytes, asked for {r.want}")
    h, g, r = pair(args, "pieces", host=lambda k, b: (k, struct.pack("<Iq", 4000000000, 0) + b[12:]) if k == 3 else (k, b))
    check("pieces: of a file nobody asked for: turned down", not received(args) and "going without" in g.text())
    stray = [p for p in WORK.rglob("evil*")]
    check("hostile: nothing written anywhere", not stray, str(stray))


def t_older(args):
    clean()
    # (a game from before this says nothing of mods, and passes over what it hears)
    h, g, r = pair(args, "older-host", host=edit(lambda m: m.pop("mods", None)))
    check("older host: as before", r.mods == 0 and "Fatal" not in g.text())

    def forget(k, b):
        if k != 1:
            return k, b
        m = json.loads(b)
        if m.get("t") == "wantMods":
            return None
        if m.get("t") == "status":
            m.pop("mods", None)
            m.pop("modsProgress", None)
        return k, json.dumps(m).encode()
    h, g, r = pair(args, "older-guest", host=edit(lambda m: m.pop("mods", None)), guest=forget)
    check("older guest: the host starts", "The round starts" in h.text())


def t_see(args):
    clean()
    tag = f"netmods{int(time.time())}"
    view = args.view or "ball"
    see = [f"-roundexec=1:OTG.Round.Weather cloud 0|1.1:OTG.Round.Time 15|2:OTG.Round.LookAt {view}|{args.settle}:OTG.Shot {tag} nohud|{args.settle + 6}:quit"]
    h, g, r = pair(args, "see", see=see, secs=400)
    for x in (h, g):
        try:
            x.p.wait(900)
        except subprocess.TimeoutExpired:
            check(f"see: {x.dir.name} finished", False, "closed after 15 min")
        x.close()
    for who in ("Host", "Guest"):
        p = PROJECT / f"Saved_NetMods{TAG}{who}" / "Screenshots" / f"{tag}.png"
        check(f"see: {who}'s picture", p.exists(), str(p))
        if p.exists():
            shutil.copyfile(p, WORK / f"{who}.png")
            print("     ", WORK / f"{who}.png")


TESTS = {n[2:]: f for n, f in list(globals().items()) if n.startswith("t_")}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tests", nargs="*", help=f"which ({', '.join(TESTS)}); all but see, if none")
    ap.add_argument("--course", required=True)
    ap.add_argument("--mod", required=True)
    ap.add_argument("--view")
    ap.add_argument("--settle", type=int, default=60, help="seconds into the round for the picture")
    ap.add_argument("--run", type=int, default=0, help="a number for each, to run some of the tests at the same time as others")
    args = ap.parse_args()
    global WORK, PORT, TAG
    if args.run:
        WORK, PORT, TAG = Path(f"{WORK}{args.run}"), PORT + 100 * args.run, str(args.run)
    setup(args)
    for n in args.tests or [t for t in TESTS if t != "see"]:
        TESTS[n](args)
    for who in ("Host", "Guest"):
        shutil.rmtree(PROJECT / f"Saved_NetMods{TAG}{who}", ignore_errors=True)
    print("All passed" if not bad else f"FAILED: {bad}")
    raise SystemExit(bool(bad))


if __name__ == "__main__":
    main()
