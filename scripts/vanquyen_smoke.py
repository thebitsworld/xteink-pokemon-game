#!/usr/bin/env python3
"""Vạn Quyển smoke routes in a simulator (PLAN 136).

Builds a save with every feature (scripts/vanquyen_test_save.py: Phi Thăng, a second life, tower record 29, sect
rank 3, linh điền, trận pháp, two disciples, beasts, pills, pháp bảo, a yêu thú waiting), then drives three routes:

  pages  Hôm nay's card opens the game, the hatching message closes, every page in turn
  fight  the yêu thú waiting, from Động phủ: the battle screen and a turn
  map    Bí cảnh, the first realm entered, a step

It fails when the simulator crashes or times out, never opens Vạn Quyển, logs an [ERR] from the game (tags VanQuyen,
VQART), or a screenshot is missing, blank, or the same as the one before it on the pages route. The screenshots stay
in --out for a look by eye.

  python3 scripts/vanquyen_smoke.py [--env pokemon-simulator-X3|pokemon-x4-pro-simulator|pokemon-metalio-plus-simulator]
                                    [--route pages|fight|map|all] [--no-build] [--out DIR] [--art DIR]

The art pack (scripts/generate_vanquyen_art.py output, its vanquyen/ folder) comes from --art, else ~/vq-art/vanquyen;
without it the screens are text only and still checked. Run from the repo root on Linux (WSL), like the other
simulator scripts. Screenshots are at the panel's size since the simulator fork's ea3eac2 (offscreen driver).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

SAVE_ENV = {
    "VQ_REALM": "9", "VQ_LK": "900000", "VQ_BEASTS": "1", "VQ_LIVES": "1", "VQ_SECT": "3", "VQ_THE_LUC": "80",
    "VQ_TOWER": "29", "VQ_FIELD": "3:200:-,1:480:-,", "VQ_FORMATIONS": "2,1,0",
    "VQ_DISCIPLES": "3:2:0:25000:80,1:0:3:1200:0", "VQ_GRADUATED": "2", "VQ_LINH_THACH": "640",
    "VQ_ROOTS": "3000,9000,2000,7000,1500", "VQ_CO_DUYEN": "0",
}

# Key readers (X3) and the X4 Pro (keys and touch): Left three times goes Hôm nay -> Cài đặt -> Ứng dụng -> the
# Vạn Quyển tab, whose page opens the game with Confirm. Not through Thư viện: in a simulator its first scan starts
# two seconds in and a Right pressed then was sometimes lost.
KEY_ROUTES = {
    "pages": ("1000:LEFT;3000:LEFT;5000:LEFT;6000:CONFIRM;10000:CONFIRM;"
              "13000:RIGHT;16000:RIGHT;19000:RIGHT;22000:RIGHT;25000:RIGHT;28000:QUIT",
              ["12000:cave", "15000:tu-luyen", "18000:linh-thu", "21000:bao-kho", "24000:bi-canh", "27000:tong-mon"]),
    "fight": ("1000:LEFT;3000:LEFT;5000:LEFT;6000:CONFIRM;10000:CONFIRM;"
              "12000:CONFIRM;15000:CONFIRM;17000:CONFIRM;20000:QUIT",
              ["14000:battle", "19000:turn"]),
    "map": ("1000:LEFT;3000:LEFT;5000:LEFT;6000:CONFIRM;10000:CONFIRM;"
            "12000:RIGHT;13000:RIGHT;14000:RIGHT;15000:RIGHT;17000:CONFIRM;"
            "20000:RIGHT;22000:QUIT",
            ["16500:bi-canh", "19500:map", "21500:map-step"]),
}
# The Plus (touch only): the Vạn Quyển tab's icon, its page's Play button, the OK button, the page tabs along the bottom.
PLUS_OPEN = "2000:TAP:450,1160;4000:TAP:340,1053;7000:TAP:340,1165"
PLUS_TABS = {"tu-luyen": 165, "linh-thu": 275, "bao-kho": 385, "bi-canh": 490, "tong-mon": 610}
PLUS_ROUTES = {
    "pages": (PLUS_OPEN + "".join(f";{10000 + 3000 * i}:TAP:{x},1176" for i, x in enumerate(PLUS_TABS.values())) +
              ";26000:QUIT",
              ["9500:cave"] + [f"{12500 + 3000 * i}:{name}" for i, name in enumerate(PLUS_TABS)]),
    "fight": (PLUS_OPEN + ";10000:TAP:340,1092;13000:TAP:180,1070;17000:QUIT", ["12500:battle", "16500:turn"]),
    "map": (PLUS_OPEN + ";10000:TAP:490,1176;12500:TAP:300,360;15500:TAP:400,350;19000:QUIT",
            ["12000:bi-canh", "15000:map", "18500:map-step"]),
}
ENVS = {
    "pokemon-simulator-X3": KEY_ROUTES,
    "pokemon-x4-pro-simulator": KEY_ROUTES,
    "pokemon-metalio-plus-simulator": PLUS_ROUTES,
}
GAME_ERROR = re.compile(r"\[ERR\] \[(VanQuyen|VQART|VQ[A-Z]*)\]")


def build(env: str) -> None:
    print(f"building {env} ...", flush=True)
    proc = subprocess.run(["pio", "run", "-e", env], cwd=ROOT, capture_output=True, text=True, errors="replace")
    if proc.returncode != 0:
        print(proc.stdout[-4000:] + proc.stderr[-4000:])
        raise SystemExit(f"{env} did not build")


def dark_share(path: Path) -> float | None:
    """Share of dark pixels in a screenshot; None without Pillow."""
    try:
        from PIL import Image
    except ImportError:
        return None
    histogram = Image.open(path).convert("L").histogram()
    return sum(histogram[:128]) / max(1, sum(histogram))


def same_image(a: Path, b: Path) -> bool:
    return a.read_bytes() == b.read_bytes()


def run_route(env: str, route: str, art: Path | None, out: Path, program: Path) -> list[str]:
    script, shots = ENVS[env][route]
    errors = []
    with tempfile.TemporaryDirectory(prefix="vq-smoke-") as tmp:
        work = Path(tmp)
        (work / "fs_" / ".crosspoint").mkdir(parents=True)
        (work / "out").mkdir()
        if art is not None:
            shutil.copytree(art, work / "fs_" / "vanquyen")
        (work / "fs_" / ".crosspoint" / "crossink-settings.json").write_text(
            '{"vanQuyenEnabled":1,"language":"VI","clockUtcOffsetQ":76,"sleepScreen":13}')
        today = int((time.time() + 7 * 3600) // 86400)
        subprocess.run([sys.executable, str(ROOT / "scripts" / "vanquyen_test_save.py"),
                        str(work / "fs_" / ".crosspoint" / "vanquyen.bin"), str(today)],
                       env={**os.environ, **SAVE_ENV}, check=True, stdout=subprocess.DEVNULL)
        shot_spec = ";".join(f"{s.split(':')[0]}:out/{s.split(':')[1]}.bmp" for s in shots)
        sim_env = {**os.environ, "SDL_VIDEODRIVER": "offscreen", "CROSSINK_SIMULATOR_PSRAM_TOTAL": "8388608",
                   "CROSSPOINT_SIM_INPUT_SCRIPT": script, "CROSSPOINT_SIM_SCREENSHOTS": shot_spec}
        try:
            proc = subprocess.run([str(program)], cwd=work, env=sim_env, capture_output=True, text=True,
                                  errors="replace", timeout=120)
            log = proc.stdout + proc.stderr
            if proc.returncode != 0:
                errors.append(f"simulator exited {proc.returncode}")
        except subprocess.TimeoutExpired as e:
            log = (e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
            errors.append("simulator timed out")
        (out / f"{route}.log").write_text(log)
        if "Entering activity: VanQuyen" not in log:
            errors.append("Vạn Quyển never opened")
        for line in log.splitlines():
            if GAME_ERROR.search(line):
                errors.append(f"game error: {line.strip()}")
        previous = None
        for spec in shots:
            name = spec.split(":")[1]
            bmp = work / "out" / f"{name}.bmp"
            if not bmp.exists():
                errors.append(f"no screenshot {name}")
                previous = None
                continue
            target = out / f"{route}-{name}.bmp"
            shutil.copy2(bmp, target)
            share = dark_share(target)
            if share is not None and share < 0.005:
                errors.append(f"screenshot {name} is blank")
            if route == "pages" and previous is not None and same_image(previous, target):
                errors.append(f"screenshot {name} is the same as the one before (input did not reach the game?)")
            previous = target
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--env", choices=sorted(ENVS), default="pokemon-simulator-X3")
    parser.add_argument("--route", choices=("pages", "fight", "map", "all"), default="all")
    parser.add_argument("--no-build", action="store_true", help="use the simulator already built")
    parser.add_argument("--out", default=str(ROOT / "vanquyen-smoke"), help="screenshots and logs (default ./vanquyen-smoke)")
    parser.add_argument("--art", help="the art pack's vanquyen/ folder (default ~/vq-art/vanquyen when it exists)")
    args = parser.parse_args()

    program = ROOT / ".pio" / "build" / args.env / "program"
    if not args.no_build or not program.exists():
        build(args.env)
    art = Path(args.art) if args.art else Path.home() / "vq-art" / "vanquyen"
    if not art.is_dir():
        print(f"no art pack at {art}: text-only screens")
        art = None
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    routes = ["pages", "fight", "map"] if args.route == "all" else [args.route]
    failed = 0
    for route in routes:
        errors = run_route(args.env, route, art, out, program)
        if errors:
            failed += 1
            print(f"FAIL {route}")
            for e in errors:
                print(f"  {e}")
        else:
            print(f"ok   {route}")
    print(f"screenshots and logs: {out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
