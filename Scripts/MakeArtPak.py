#!/usr/bin/env python3
"""Makes the art package of a mod: a pak of the assets its structures draw with.

A mod's folder holds the Data Assets of the simulation (DA_*, which a peer gets from the host as the mod's bundle) and the art (meshes, materials, textures). The
package is the art alone, with the paths of its files from the Content folder of the plugin, so that a peer mounts it where the plugin's content is. The host
sends the package named for the mod's pack id to the peers that lack it (see docs/content-assets.md, Fetching a mod).

What goes into the package is what is in the folder now, uncooked: that is a package for the editor of the same engine. A game needs a package of cooked
assets for its platform, which is a build step of its own (cook, then pak the cooked files of the mod with the same relative paths): this script takes them
with --cooked <folder of the cooked content of the plugin>.

    python Scripts/MakeArtPak.py --engine D:/dev/UnrealEngine [--mod SampleMod] [--cooked <folder>] [--out <folder>]
"""

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ASSET_EXTENSIONS = {".uasset", ".uexp", ".ubulk", ".uptnl"}


def main() -> int:
    plugin = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--engine", required=True, help="the engine folder (the one with Engine/Binaries/Win64/UnrealPak.exe)")
    parser.add_argument("--mod", default="SampleMod", help="the mod's folder in the plugin's Content folder")
    parser.add_argument("--cooked", help="the folder of the cooked content of the plugin, to pack instead of the uncooked assets")
    parser.add_argument("--out", help="where the package is made (default: the Art folder of the plugin)")
    options = parser.parse_args()

    content = plugin / "Content"
    mod = content / options.mod
    registry = json.loads((mod / "Registry.json").read_text())
    pack = registry["pack"]
    source_root = Path(options.cooked) if options.cooked else content
    source = source_root / options.mod

    files = sorted(path for path in source.rglob("*") if path.suffix.lower() in ASSET_EXTENSIONS and not path.stem.startswith("DA_"))
    if not files:
        print(f"{source} has no art: nothing to pack", file=sys.stderr)
        return 1

    out = Path(options.out) if options.out else plugin / "Art"
    out.mkdir(parents=True, exist_ok=True)
    package = out / f"{pack}.pak"
    with tempfile.TemporaryDirectory() as temp:
        response = Path(temp) / "files.txt"
        response.write_text("".join(f'"{path}" "{path.relative_to(source_root).as_posix()}"\n' for path in files))
        unreal_pak = Path(options.engine) / "Engine" / "Binaries" / "Win64" / "UnrealPak.exe"
        result = subprocess.run([str(unreal_pak), str(package), f"-Create={response}"], capture_output=True, text=True)
        if result.returncode != 0 or not package.exists():
            print(result.stdout + result.stderr, file=sys.stderr)
            return 1
    print(f"{package}: {len(files)} files, {package.stat().st_size} bytes")
    for path in files:
        print("  " + path.relative_to(source_root).as_posix())
    return 0


if __name__ == "__main__":
    sys.exit(main())
