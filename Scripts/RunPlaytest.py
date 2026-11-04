#!/usr/bin/env python3
"""Starts several windows of the factory prototype that play with each other: one hosts, the others join it.

Each window is a game of its own on this machine (Unreal listen server and clients over localhost), tiled across the screen. Players build with the
mouse; --bots makes some peers play by themselves. Close the host's window (or press Ctrl+C here) to end the session.

    python Scripts/RunPlaytest.py --engine D:/dev/UnrealEngine --project D:/dev/AssetInspectorGit/AssetInspectorGit.uproject --players 3

With --duration N the run ends by itself after N seconds and is checked: every peer must report, none halted by a desync, the peers must agree
up to the last checkpoint, and every bot must have buildings standing. Build the editor target of the project first.
"""

import argparse
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

MAP = "/Engine/Maps/Entry"
PLAY = re.compile(
    r"PLAY player=(\d+) of (\d+) tick=(\d+) verified=(\d+) halted=(\d) buildings=(\d+) placed=(\d+) refused=(\d+) mined=(\d+) delivered=(\d+) produced=(\d+) owners=([\d,]+)"
)
# The ticks between the last checkpoint everyone agreed on and the end of the run that are not a sign of trouble: a checkpoint's hashes need a round trip
AGREEMENT_SLACK = 150


def window_args(index: int, size: tuple, cols: int) -> list:
    width, height = size
    x = (index % cols) * width
    y = (index // cols) * (height + 40)
    return ["-game", "-windowed", f"-ResX={width}", f"-ResY={height}", f"-WinX={x}", f"-WinY={y}", "-nosplash", "-nosound"]


def launch(exe: Path, project: Path, log: Path, args: list) -> subprocess.Popen:
    command = [str(exe), str(project)] + args + [f"-abslog={log}"]
    return subprocess.Popen(command)


def report_of(log: Path):
    if not log.exists():
        return None
    for line in log.read_text(errors="replace").splitlines():
        match = PLAY.search(line)
        if match:
            return [int(value) for value in match.groups()[:11]] + [[int(n) for n in match.group(12).split(",")]]
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine", required=True, type=Path, help="the Unreal Engine directory (the one with Engine/)")
    parser.add_argument("--project", required=True, type=Path, help="the .uproject that has the plugin")
    parser.add_argument("--players", default=3, type=int, help="seats in the game and windows to open (default 3)")
    parser.add_argument("--bots", default=0, type=int, help="how many of the joining windows play by themselves (the last ones)")
    parser.add_argument("--host-bot", action="store_true", help="the host plays by itself too")
    parser.add_argument("--size", default="960x540", help="window size, WIDTHxHEIGHT (default 960x540)")
    parser.add_argument("--cols", default=2, type=int, help="windows per row on the screen (default 2)")
    parser.add_argument("--port", default=17777, type=int)
    parser.add_argument("--seed", default=2024, type=int, help="the world's seed")
    parser.add_argument("--join-delay", default=6.0, type=float, help="seconds between one window starting and the next (default 6)")
    parser.add_argument("--duration", default=0, type=int, help="end by itself after this many seconds of play and check the result (default: run until closed)")
    parser.add_argument("--shots", action="store_true", help="with --duration, each window saves a screenshot (name.png in the log folder) shortly before it ends")
    parser.add_argument("--verbose", action="store_true", help="LogDFSim and LogDFSimNet at Verbose in every window")
    options = parser.parse_args()

    exe = options.engine / "Engine" / "Binaries" / "Win64" / "UnrealEditor.exe"
    if not exe.exists():
        print(f"{exe} does not exist; build the editor target of the project first", file=sys.stderr)
        return 2
    if options.players < 2 or options.bots > options.players - 1:
        print("--players must be at least 2 and --bots at most players - 1", file=sys.stderr)
        return 2
    width, height = (int(part) for part in options.size.lower().split("x"))

    folder = Path(tempfile.mkdtemp(prefix="dfsim_play_"))
    print(f"logs: {folder}")
    common = ["-DFSimPlay", f"-DFSimPlayers={options.players}", f"-DFSimSeed={options.seed}"]
    if options.verbose:
        common.append("-LogCmds=LogDFSim Verbose, LogDFSimNet Verbose")

    processes = []
    logs = []
    started = time.time()

    def spawn(index: int, name: str, args: list) -> None:
        log = folder / f"{name}.log"
        logs.append((name, log))
        if options.shots and options.duration > 0:
            args = args + [f"-DFSimPlayShot={folder / (name + '.png')}"]
        processes.append(launch(exe, options.project, log, args))
        print(f"started {name} (window {index})")

    # Windows are timed to end together: the one that starts later stops sooner
    def exit_args(offset: float, extra: float = 0.0) -> list:
        return [f"-DFSimPlayExit={max(5, int(options.duration - offset + extra))}"] if options.duration > 0 else []

    spawn(0, "host", [f"{MAP}?listen", f"-port={options.port}", *window_args(0, (width, height), options.cols), *common, *(["-DFSimBot"] if options.host_bot else []), *exit_args(0, 8)])
    try:
        for joiner in range(1, options.players):
            time.sleep(options.join_delay)
            bot = joiner > options.players - 1 - options.bots
            offset = time.time() - started
            spawn(joiner, f"client{joiner}", [MAP, f"-ExecCmds=open 127.0.0.1:{options.port}", *window_args(joiner, (width, height), options.cols), *common, *(["-DFSimBot"] if bot else []), *exit_args(offset)])

        if options.duration > 0:
            deadline = time.time() + options.duration + 40
            while time.time() < deadline and any(process.poll() is None for process in processes):
                time.sleep(1.0)
        else:
            print("playing; close the host's window or press Ctrl+C to end")
            while all(process.poll() is None for process in processes):
                time.sleep(1.0)
    except KeyboardInterrupt:
        pass
    finally:
        for process in processes:
            if process.poll() is None:
                process.terminate()
        for process in processes:
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()

    if options.duration <= 0:
        return 0

    problems = []
    reports = {}
    for name, log in logs:
        report = report_of(log)
        print(f"{name}: {report}")
        if report is None:
            problems.append(f"{name} did not report")
            continue
        player, seats, tick, verified, halted, buildings = report[0], report[1], report[2], report[3], report[4], report[5]
        reports[player] = report
        if halted:
            problems.append(f"{name} (player {player}) was halted by a desync")
        if tick - verified > AGREEMENT_SLACK:
            problems.append(f"{name} (player {player}) only knows the peers agree up to tick {verified} of {tick}")
        if buildings == 0:
            problems.append(f"{name} (player {player}) ended with no buildings")
    if sorted(reports) != list(range(options.players)):
        problems.append(f"expected players 0..{options.players - 1}, got {sorted(reports)}")
    bots = ([0] if options.host_bot else []) + list(range(options.players - options.bots, options.players))
    for player in bots:
        if player in reports and reports[player][11][player] == 0:
            problems.append(f"bot player {player} has no buildings standing")

    if problems:
        print("FAILED:\n  " + "\n  ".join(problems))
        return 1
    print("OK: every peer reported, none desynced, and the peers agree to the last checkpoint")
    return 0


if __name__ == "__main__":
    sys.exit(main())
