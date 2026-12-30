"""Offscreen UE comparison on the same local exports and graphics preset. Close the editor first."""
import argparse
import csv
from datetime import datetime
import json
import math
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import uuid

PROJECT = Path(__file__).resolve().parents[1] / "OpenTeeGolf"
SAVED = PROJECT / "Saved"
EDITOR = Path("C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe")
# LookAt takes a target in level centimetres, camera distance, elevation and yaw.
VIEWS = {
    "Majestic_Springs_Golf_Club": {
        "tee": "97565 143556 1506 920 270 -42",
        "sand": "120116 118109 1696 480 155 -78",
        "bank": "102900 128350 1394 1080 280 -148",
        "green": "121072 119584 1683 2500 655 -85",
    },
    "The_Fairmont_Banff_Springs_Golf_Course": {
        "valley": "226683 170998 882 905 295 -11.75",
        "cut": "241000 167716 690 348 132 -40",
        "ridge": "236474 168962 1460 10000 40 -11.75",
    },
}
FOREST_VIEWS = {
    "wood": "121488 114958 2260 2230 -208 -86",
    "shrub": "121565 115125 1995 945 33 -86",
    "grove": "122978 117510 2130 2050 -219 -28",
}
TURF_VIEWS = {
    "landing": "113000 130000 1300 6900 1770 -41",
    "approach": "115824 127460 1310 1120 163 -55",
    "fairway": "113000 130000 1300 315 80 -41",
    "seam": "114000 131075 1298 475 122 -42",
    "lie": "113000 130000 1300 89 29 -41",
}
PATH_VIEWS = {
    "bend": "96477 142816 1481 685 168 -51",
    "lane": "108115 135544 1282 435 113 -22",
    "stone": "108115 135544 1282 154 88 13",
    "rise": "118002 130422 1267 560 180 142",
    "apron": "114302 133391 1251 1080 660 -49",
    "trail": "122585 122797 1364 490 118 -20",
}
BUNKER_VIEWS = {
    "sand": VIEWS["Majestic_Springs_Golf_Club"]["sand"],
    "rake": "120276 117686 1685 115 104 -36",
    "face": "120280 117280 1781 365 102 -94",
    "lip": "119815 117695 1752 153 82 -149",
    "fairway": "115240 124730 1410 1290 385 -58",
    "green": VIEWS["Majestic_Springs_Golf_Club"]["green"],
}
WATER_VIEWS = {
    "bank": VIEWS["Majestic_Springs_Golf_Club"]["bank"],
    "edge": "102645 128455 1401 340 122 -125",
    "shallows": "102297 128605 1395 426 305 -58",
    "pond": "103690 131050 1401 3670 310 58",
    "surface": "103701 130045 1401 1120 124 104",
    "shore": "103100 128270 1401 2150 576 -116",
}
GREEN_VIEWS = {
    "green": VIEWS["Majestic_Springs_Golf_Club"]["green"],
    "pin": "121800 119341 1698 905 145 -45",
    "putt": "121072 119584 1683 210 55 -85",
    "grain": "121072 119584 1683 72 28 65",
    "collar": "122453 119500 1692 430 110 -70",
    "fringe": "122514 119500 1691 160 57 32",
}
TEE_VIEWS = {
    "tee": VIEWS["Majestic_Springs_Golf_Club"]["tee"],
    "address": "97565 143556 1506 440 145 -41",
    "marker": "97768 143711 1512 62 42 -12",
    "divots": "97574 143704 1506 95 85 -41",
    "cut": "97960 144005 1505 440 105 -67",
    "pad": "97565 143556 1506 1910 1250 -15",
}


def timings(log):
    # UE's frame counter wraps at 1000. Measure only a short, settled interval
    # before each capture, excluding readback, camera moves and course loading.
    samples = {}
    start = None
    for stamp, frame, cmd in re.findall(
            r"^\[([\d.:-]+)\]\[ *(\d+)\]LogOTGRound: Display: \(roundexec\) (.+)$", log, re.M):
        if cmd == "r.VSync":
            start = datetime.strptime(stamp, "%Y.%m.%d-%H.%M.%S:%f"), int(frame)
        elif cmd.startswith("OTG.Shot ") and start:
            dt = (datetime.strptime(stamp, "%Y.%m.%d-%H.%M.%S:%f") - start[0]).total_seconds()
            frames = (int(frame) - start[1]) % 1000
            if 178 <= frames <= 182 and dt > 0:
                samples[cmd.split()[1].split("_")[-1]] = dict(frames=frames, ms=round(1000*dt/frames, 2))
            start = None
    return samples


def profile_timings(path, views):
    """Measure both normal frames and the hitch immediately after a camera cut."""
    with path.open(encoding="utf-8-sig", newline="") as f:
        rows = list(csv.reader(f))
    # UE repeats the header at the end with counters added during capture.
    header = next(row for row in reversed(rows) if row and row[0] == "EVENTS")
    frames = [row for row in rows if row and row[0] != "EVENTS" and not row[0].startswith("[HasHeader")]
    cuts = [i for i, row in enumerate(frames) if "Cmd: OTG.Round.LookAt " in row[0]]
    starts = [i for i, row in enumerate(frames) if "Cmd: r.VSync" in row[0]]
    shots = [i for i, row in enumerate(frames) if "Cmd: OTG.Shot " in row[0]]
    if not len(cuts) == len(starts) == len(shots) == len(views):
        raise RuntimeError(f"Missing camera or timing events in {path}")

    def values(key, start, stop):
        col = header.index(key)
        return [float(row[col]) for row in frames[start:stop]]

    results = {}
    for name, cut, start, shot in zip(views, cuts, starts, shots):
        if not cut + 12 < start or not 178 <= shot - start <= 182:
            raise RuntimeError(f"Unexpected frame interval for {name} in {path}")
        sample = sorted(values("FrameTime", start + 6, shot - 6))
        stats = {"p95_ms": round(sample[math.ceil(.95 * len(sample)) - 1], 2)}
        for key in ("GameThreadTime", "RenderThreadTime", "GPUTime"):
            stats[key + "_ms"] = round(sum(values(key, start + 6, shot - 6)) / len(sample), 2)
        # Exclude the opening view, which has no preceding measured camera.
        if cut != cuts[0]:
            stats["cut_peak_ms"] = round(max(values("FrameTime", cut, cut + 12)), 2)
        results[name] = stats
    return results


def run(course, views, args, out):
    tag = "views" + uuid.uuid4().hex[:10]
    commands = ["1.1:OTG.Round.Time 16.5"]
    if args.tees:
        # Keep free flight's 1.5 m floor from lifting the marker close-up.
        commands.append("1.2:OTG.Camera.MinHeight 0.4")
    if args.weather == "calm":
        commands.insert(0, "1:OTG.Round.Weather cloud 0")
    if args.profile:
        commands.extend([f"1.7:csvprofile STARTFILE={tag}.csv", "1.8:csvprofile START"])
        if course == "Majestic_Springs_Golf_Club" and not (args.paths or args.bunkers or args.water or args.greens or args.tees):
            views = dict(views, putt="121072 119584 1683 210 55 -85", lowtee="97565 143556 1506 235 56 -42")
    t = 2
    for i, (name, camera) in enumerate(views.items()):
        commands.append(f"{t}:OTG.Round.LookAt {camera}")
        t += 40 if not i else 18
        commands.extend([f"{t}:r.VSync", f"{t+10}:OTG.Shot {tag}_{name} nohud"])
        t += 12
    if args.profile:
        commands.append(f"{t}:csvprofile STOP")
        t += 4
    commands.append(f"{t}:quit")
    log = out / f"{course}.log"
    cmd = [args.editor, PROJECT / "OpenTeeGolf.uproject", "-game", "-unattended", "-nosplash",
           "-nosound", "-nocaddie", "-noupdate", "-onlinebackup=off", "-RenderOffscreen", "-windowed", "-ForceRes", "-ResX=1600",
           "-ResY=900", "-UseFixedTimeStep", "-FPS=18", "-weather=" + args.weather, "-hole=1", "-pin=Saturday",
           "-tee=Blue" if course.startswith("Majestic") else "-tee=White", "-course=" + course,
           f"-otgmonth={args.month}", "-abslog=" + str(log), "-roundexec=" + "|".join(commands)]
    if args.oldfurniture:
        cmd.append("-oldfurniture")
    # UE saves the requested window size on exit. Isolate each run so it
    # cannot overwrite a player's preferences or another session's changes.
    with tempfile.TemporaryDirectory(prefix="OTGViews") as folder:
        settings = SAVED / "Config" / "WindowsEditor" / "GameUserSettings.ini"
        local = Path(folder) / "GameUserSettings.ini"
        if settings.exists():
            shutil.copyfile(settings, local)
        subprocess.run([*cmd, f"-GameUserSettingsINI={local}"], check=True, timeout=900)
    report = log.read_text(encoding="utf8", errors="replace")
    errors = [line for line in report.splitlines() if "Failed to compile Material" in line
              or "LogShaderCompilers: Error:" in line or "Fatal error:" in line]
    if errors:
        raise RuntimeError(f"Rendering error in {log}: {errors[0]}")
    samples = timings(report)
    if args.profile:
        profile = out / f"{course}.csv"
        (SAVED / "Profiling" / "CSV" / f"{tag}.csv").replace(profile)
        for name, stats in profile_timings(profile, views).items():
            samples[name].update(stats)
    for name in views:
        (SAVED / "Screenshots" / f"{tag}_{name}.png").replace(out / f"{name}.png")
        if name not in samples:
            raise RuntimeError(f"No frame timing for {name}. Check {log}")
        samples[name]["look_at"] = views[name]
    print(course, samples, flush=True)
    return samples


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--editor", type=Path, default=EDITOR)
    ap.add_argument("--course", choices=VIEWS)
    ap.add_argument("--month", type=int, choices=range(1, 13), default=10)
    ap.add_argument("--weather", choices=("calm", "rain", "storm"), default="calm")
    ap.add_argument("--oldfurniture", action="store_true", help="Use the original procedural course furniture")
    focus = ap.add_mutually_exclusive_group()
    focus.add_argument("--paths", action="store_true", help="Only the Majestic Springs cart path cameras")
    focus.add_argument("--bunkers", action="store_true", help="Only the Majestic Springs sand and bunker lip cameras")
    focus.add_argument("--greens", action="store_true", help="Only the Majestic Springs putting green and fringe cameras")
    focus.add_argument("--tees", action="store_true", help="Only the Majestic Springs tee box cameras")
    ap.add_argument("--water", action="store_true", help="Majestic Springs pond and shoreline cameras, optionally with another detail test")
    ap.add_argument("--forest", action="store_true",
                    help="Include three closer Majestic Springs views of the woodland edge and shrubs")
    ap.add_argument("--turf", action="store_true",
                    help="Include the Majestic Springs first fairway from landing height to blade level")
    ap.add_argument("--profile", action="store_true",
                    help="Record Unreal CSV frame timings and camera-cut peaks, including two close views at Majestic")
    args = ap.parse_args()
    focused_views = {}
    if args.tees:
        focused_views = TEE_VIEWS
    elif args.greens:
        focused_views = GREEN_VIEWS
    elif args.paths:
        focused_views = PATH_VIEWS
    elif args.bunkers:
        focused_views = BUNKER_VIEWS
    if args.water:
        focused_views = {**WATER_VIEWS, **focused_views}
    if focused_views:
        if args.forest or args.turf or args.course not in (None, "Majestic_Springs_Golf_Club"):
            ap.error("The selected detail test uses its own set of Majestic Springs cameras")
        args.course = "Majestic_Springs_Golf_Club"
    out = SAVED / "CourseViews" / datetime.now().strftime("%Y%m%d-%H%M%S")
    out.mkdir(parents=True)
    print(out, flush=True)
    results = {"month": args.month, "weather": args.weather, "resolution": [1600, 900], "courses": {}}
    for course, views in VIEWS.items():
        if not args.course or course == args.course:
            if args.forest and course == "Majestic_Springs_Golf_Club":
                views = {**views, **FOREST_VIEWS}
            if args.turf and course == "Majestic_Springs_Golf_Club":
                views = {**views, **TURF_VIEWS}
            results["courses"][course] = run(course, focused_views or views, args, out)
            (out / "timings.json").write_text(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
