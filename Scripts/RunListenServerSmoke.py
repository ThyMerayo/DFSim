#!/usr/bin/env python3
"""Plays a short game of the toy simulation (or, with --factory, the factory) between two real Unreal processes, a listen server and a client, and
checks that they ran the same game: both reach the tick limit, nobody halted on a desync, and the checksum of an
early checkpoint and the commands up to it are the same on both.

    python Scripts/RunListenServerSmoke.py --engine D:/dev/UnrealEngine --project D:/dev/AssetInspectorGit/AssetInspectorGit.uproject

The processes run with -DFSimSmoke, which makes DFSimFactoryRuntime host or join and queue commands by itself (see
Source/DFSimFactoryRuntime/Private/DFSimSmoke.cpp). Build the editor target first. Exits 0 when the game agrees.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

MAP = "/Engine/Maps/Entry"
FACTORY = re.compile(r"FACTORY buildings=(\d+) mined=(\d+) delivered=(\d+) produced=(\d+) refused=(\d+) kinds=(\d+) content=([0-9a-f]+)")
RESULT = re.compile(r"RESULT player=(\d+) tick=(\d+) halted=(\d) verified=(\d+) checksum=([0-9a-f]+) commands=(\d+)")


def launch(exe: Path, project: Path, log: Path, args: list[str]) -> subprocess.Popen:
    command = [str(exe), str(project)] + args + ["-game", "-nullrhi", "-nosplash", "-nosound", "-unattended", "-DFSimSmoke", f"-abslog={log}"]
    return subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def result_of(log: Path):
    if not log.exists():
        return None
    for line in log.read_text(errors="replace").splitlines():
        match = RESULT.search(line)
        if match:
            return tuple(match.groups())
    return None


def factory_of(log: Path):
    if not log.exists():
        return None
    for line in log.read_text(errors="replace").splitlines():
        match = FACTORY.search(line)
        if match:
            return tuple(int(value) for value in match.groups()[:6]) + (match.group(7),)
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine", required=True, type=Path)
    parser.add_argument("--project", required=True, type=Path)
    parser.add_argument("--port", default=7777, type=int)
    parser.add_argument("--timeout", default=180, type=int, help="seconds to wait for the game to finish")
    parser.add_argument("--late", action="store_true", help="the host starts alone and the client joins the game in progress")
    parser.add_argument("--factory", action="store_true", help="play the factory simulation: both peers build a line that mines, smelts and stores")
    parser.add_argument("--mods", action="store_true", help="with --factory: the host plays with the sample mod, which the client learns of from the host (it has it too)")
    parser.add_argument("--fetch", action="store_true", help="with --mods: the client pretends it does not have the sample mod installed, and gets it from the host")
    parser.add_argument("--verbose", action="store_true", help="run both peers with LogDFSim and LogDFSimNet at Verbose")
    options = parser.parse_args()

    exe = options.engine / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"
    if not exe.exists():
        print(f"missing {exe}", file=sys.stderr)
        return 2

    folder = Path(tempfile.mkdtemp(prefix="dfsim_smoke_"))
    host_log, client_log = folder / "host.log", folder / "client.log"
    extra = (["-DFSimLate"] if options.late else []) + (["-DFSimFactory"] if options.factory else [])
    if options.verbose:
        extra.append("-LogCmds=LogDFSim Verbose, LogDFSimNet Verbose")
    host_extra = list(extra)
    client_extra = list(extra)
    pack = None
    if options.mods or options.fetch:
        registry = json.loads((Path(__file__).resolve().parent.parent / "Content" / "SampleMod" / "Registry.json").read_text())
        pack = registry["pack"]
        host_extra.append(f"-DFSimMods={pack}")
    if options.fetch:
        # What an earlier run fetched is kept by hash and used again, so it is cleared for the client to have to fetch
        shutil.rmtree(Path(options.project).resolve().parent / "Saved" / "DFSimArt" / "Fetched", ignore_errors=True)
        client_extra.append(f"-DFSimHideMods={pack}")
    host = launch(exe, options.project, host_log, [f"{MAP}?listen", f"-port={options.port}", *host_extra])
    time.sleep(25 if options.late else 15)
    client = launch(exe, options.project, client_log, [MAP, f"-ExecCmds=open 127.0.0.1:{options.port}", *client_extra])

    deadline = time.time() + options.timeout
    while time.time() < deadline and (host.poll() is None or client.poll() is None):
        time.sleep(1)
    for process in (host, client):
        if process.poll() is None:
            process.kill()

    host_result, client_result = result_of(host_log), result_of(client_log)
    print(f"logs: {folder}")
    print(f"host:   {host_result}")
    print(f"client: {client_result}")
    if host_result is None or client_result is None:
        print("FAIL: a peer never reported; see the logs", file=sys.stderr)
        return 1

    problems = []
    ticks, verified_min = (1500, 1400) if options.late else (300, 270)
    for name, (player, tick, halted, verified, checksum, commands) in (("host", host_result), ("client", client_result)):
        if int(tick) < ticks:
            problems.append(f"{name} stopped at tick {tick}")
        if halted != "0":
            problems.append(f"{name} halted on a desync")
        if int(verified) < verified_min:
            problems.append(f"{name} verified only {verified} ticks")
    if options.late:
        # A late joiner has no replay from tick zero; the detectors comparing both peers' hashes are the check
        joined = re.search(r"Joined the game in progress as player (\d+) at tick (\d+)", client_log.read_text(errors="replace")) if client_log.exists() else None
        print(f"joined: {joined.group(0) if joined else None}")
        if not joined or int(joined.group(2)) == 0:
            problems.append("the client did not join a game in progress")
    else:
        if host_result[4] != client_result[4] or int(host_result[4], 16) == 0:
            problems.append("the checksums differ or are missing")
        if host_result[5] != client_result[5]:
            problems.append("the commands differ")
    if options.factory:
        for name, log in (("host", host_log), ("client", client_log)):
            made = factory_of(log)
            print(f"{name} factory: {made}")
            if made is None:
                problems.append(f"{name} did not report its factory")
            else:
                buildings, mined, delivered, produced, refused, kinds, content = made
                if buildings < 5 or mined == 0 or produced == 0 or delivered == 0:
                    problems.append(f"{name}'s factory did not work: {made}")
                if kinds != (6 if pack else 5):
                    problems.append(f"{name} has {kinds} kinds of structure: the mod was {'not ' if pack else ''}expected")
        if factory_of(host_log) and factory_of(client_log) and factory_of(host_log)[6] != factory_of(client_log)[6]:
            problems.append("the peers have different content")
    if options.fetch:
        fetched = re.search(rf"Received content {pack} from the host \((\d+) bytes\)", client_log.read_text(errors="replace"))
        print(f"fetched: {fetched.group(0) if fetched else None}")
        if not fetched:
            problems.append("the client did not fetch the mod from the host")
        # The mod has an art package (Art/<pack>.pak): the client asks for it as well, and either mounts it or finds that what it holds is installed already
        art = re.findall(r"Received content ([0-9a-f]{16}) from the host", client_log.read_text(errors="replace"))
        print(f"fetched content: {art}")
        if len(art) < 2:
            problems.append("the client did not fetch the art package of the mod")
    if host_result[0] == client_result[0]:
        problems.append("both peers are the same player")
    for problem in problems:
        print("FAIL:", problem, file=sys.stderr)
    if not problems:
        print("OK: both peers ran the same game")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
