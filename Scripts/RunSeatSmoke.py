#!/usr/bin/env python3
"""Checks, over real Unreal processes, that a seat belongs to the player it was given to.

A listen server with four seats (the host and three others) plays the factory game; the players identify themselves with an id in the login URL.

    alpha, bravo and charlie join and take seats 1, 2 and 3        (the game is full)
    delta joins                                                   refused: no seat is free
    alpha leaves                                                  seat 1 is empty, and kept for alpha
    delta tries again                                             refused: the empty seat is not delta's
    alpha comes back                                              gets seat 1 again, and joins the game in progress

    python Scripts/RunSeatSmoke.py --engine D:/dev/UnrealEngine --project D:/dev/AssetInspectorGit/AssetInspectorGit.uproject

The processes run headless (-nullrhi) with -DFSimPlay (see Source/DFSimFactoryRuntime/Private/DFSimPlay.cpp); the checks read the host's log and what each peer
reports when it ends. Build the editor target of the project first. Exits 0 when everything went as listed.
"""

import argparse
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

MAP = "/Engine/Maps/Entry"
SEATS = 4
PLAY = re.compile(r"PLAY player=(\d+) of (\d+) tick=(\d+) verified=(\d+) halted=(\d)")
# The ticks between the last checkpoint everyone agreed on and the end of a run that are not a sign of trouble
AGREEMENT_SLACK = 150


def launch(exe: Path, project: Path, log: Path, args: list) -> subprocess.Popen:
    command = [str(exe), str(project)] + args + ["-game", "-nullrhi", "-nosplash", "-nosound", "-unattended", "-DFSimPlay", f"-DFSimPlayers={SEATS}", "-DFSimMinPlayers=1", f"-abslog={log}"]
    return subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def text_of(log: Path) -> str:
    return log.read_text(errors="replace") if log.exists() else ""


def wait_for(log: Path, pattern: str, timeout: float, count: int = 1) -> bool:
    """Waits until the log has the pattern at least this many times"""
    deadline = time.time() + timeout
    while time.time() < deadline:
        if len(re.findall(pattern, text_of(log))) >= count:
            return True
        time.sleep(1.0)
    return False


def report_of(log: Path):
    match = PLAY.search(text_of(log))
    return tuple(int(value) for value in match.groups()) if match else None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine", required=True, type=Path, help="the Unreal Engine directory (the one with Engine/)")
    parser.add_argument("--project", required=True, type=Path, help="the .uproject that has the plugin")
    parser.add_argument("--port", default=17788, type=int)
    parser.add_argument("--verbose", action="store_true", help="LogDFSim and LogDFSimNet at Verbose in every process")
    options = parser.parse_args()

    exe = options.engine / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"
    if not exe.exists():
        print(f"missing {exe}", file=sys.stderr)
        return 2

    folder = Path(tempfile.mkdtemp(prefix="dfsim_seats_"))
    print(f"logs: {folder}")
    common = ["-LogCmds=LogDFSim Verbose, LogDFSimNet Verbose"] if options.verbose else []
    started = time.time()
    total = 190  # seconds of play for the host; the others end together with it
    processes = {}
    logs = {}
    problems = []

    def spawn(name: str, args: list, exit_after: int = 0) -> None:
        logs[name] = folder / f"{name}.log"
        extra = [f"-DFSimPlayExit={exit_after}"] if exit_after > 0 else []
        processes[name] = launch(exe, options.project, logs[name], args + extra + common)
        print(f"{time.time() - started:5.0f}s started {name}")

    def join(name: str, player_id: str, exit_after: int = 0) -> None:
        if exit_after <= 0:
            exit_after = max(5, int(total - (time.time() - started)))
        spawn(name, [MAP, f"-ExecCmds=open 127.0.0.1:{options.port}?DFSimId={player_id}"], exit_after)

    def step(ok: bool, what: str) -> bool:
        print(f"{time.time() - started:5.0f}s {'ok  ' if ok else 'FAIL'} {what}")
        if not ok:
            problems.append(what)
        return ok

    host_log = folder / "host.log"
    try:
        spawn("host", [f"{MAP}?listen", f"-port={options.port}"], total)
        host = logs["host"]
        if not step(wait_for(host, r"Hosting a session", 90), "the host is hosting"):
            raise RuntimeError("the host never started")

        # Three players fill the game. Alpha plays for a minute and leaves.
        join("alpha", "alpha-01", 60)
        step(wait_for(host, r"\(player alpha-01\) connected and takes seat 1 ", 90), "alpha takes seat 1")
        join("bravo", "bravo-01")
        step(wait_for(host, r"\(player bravo-01\) connected and takes seat 2 ", 90), "bravo takes seat 2")
        join("charlie", "charlie1")
        step(wait_for(host, r"\(player charlie1\) connected and takes seat 3 ", 90), "charlie takes seat 3")

        # The game is full: a newcomer is refused
        join("delta", "delta-01")
        step(wait_for(host, r"Player delta-01 cannot join: no seat is free", 90), "delta is refused when the game is full")
        processes["delta"].terminate()

        # Alpha leaves; the seat is empty but kept for them, so delta is refused again
        step(wait_for(host, r"Player 1 left: the host plays their seat empty and keeps it for them", 150), "alpha leaves and the seat is kept")
        join("delta2", "delta-01")
        step(wait_for(host, r"Player delta-01 cannot join: no seat is free", 90, count=2), "delta is refused again while the empty seat is alpha's")
        processes["delta2"].terminate()

        # Alpha comes back to their own seat, in a game in progress
        join("alpha2", "alpha-01")
        step(wait_for(host, r"\(player alpha-01\) returns to their seat 1 ", 90), "alpha returns to seat 1")

        # The rest plays on until everybody's time is up
        deadline = time.time() + total + 60
        while time.time() < deadline and any(processes[name].poll() is None for name in ("host", "bravo", "charlie", "alpha2")):
            time.sleep(1.0)
    except RuntimeError as error:
        problems.append(str(error))
    finally:
        for process in processes.values():
            if process.poll() is None:
                process.terminate()
        for process in processes.values():
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()

    host_text = text_of(host_log)
    for player_id, seat in (("alpha-01", 1), ("bravo-01", 2), ("charlie1", 3)):
        taken = re.findall(rf"\(player {player_id}\) (?:connected and takes|returns to their) seat (\d+) ", host_text)
        if not taken or any(int(value) != seat for value in taken):
            problems.append(f"{player_id} was not always given seat {seat}: {taken}")
    if re.search(r"\(player delta-01\) (?:connected and takes|returns to their) seat", host_text):
        problems.append("delta was given a seat")

    # What each peer ended with: nobody halted, and the checksums the peers exchange agree up to the end
    for name, seat in (("host", 0), ("alpha", 1), ("bravo", 2), ("charlie", 3), ("alpha2", 1)):
        report = report_of(logs[name]) if name in logs else None
        print(f"{name}: {report}")
        if report is None:
            problems.append(f"{name} did not report")
            continue
        player, seats, tick, verified, halted = report
        if player != seat:
            problems.append(f"{name} played seat {player}, expected {seat}")
        if halted:
            problems.append(f"{name} was halted by a desync")
        if tick - verified > AGREEMENT_SLACK:
            problems.append(f"{name} only knows the peers agree up to tick {verified} of {tick}")

    if problems:
        print("FAILED:\n  " + "\n  ".join(problems))
        return 1
    print("OK: every player got their own seat back, and nobody took a seat kept for somebody else")
    return 0


if __name__ == "__main__":
    sys.exit(main())
