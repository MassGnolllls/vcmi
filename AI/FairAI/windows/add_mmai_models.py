"""Adds the official MMAI models to the FairAI Windows package: folder MMAI-models next to VCMI_launcher.exe.

The models come unchanged from the MMAI mod release pinned in arena/worker/mods.json (archive URL and SHA-256);
the script stops with an error when the download has another checksum, and nothing is added.
MMAI uses these models only when the models of the installed MMAI mod cannot be loaded (AI/MMAI/BAI/router.cpp):
a mod whose models are missing or of a newer format would otherwise leave MMAI to its scripted fallback.

add_mmai_models.py PACKAGE_ZIP MODS_JSON
"""
import hashlib
import json
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

FOLDER = "MMAI-models"
NOTE = """Models of the MMAI mod (version 1.5) by Simeon Manolov - https://smanolloff.github.io/projects/vcmi-gym
License: Apache License, Version 2.0 - http://www.apache.org/licenses/LICENSE-2.0
Taken unchanged from {url}
(SHA-256 of that archive: {sha256}).

FairAI's MMAI uses these models only when the models of the installed MMAI mod cannot be loaded.
The mod itself (its settings: temperature, seed) stays as it is.
"""


def main():
    package, mods = Path(sys.argv[1]), Path(sys.argv[2])
    pin = json.loads(mods.read_text(encoding="utf-8"))["mmai"]

    with tempfile.TemporaryDirectory() as tmp:
        archive = Path(tmp) / "mod.zip"
        with urllib.request.urlopen(pin["archive"], timeout=300) as response, open(archive, "wb") as out:
            while True:
                chunk = response.read(1 << 20)
                if not chunk:
                    break
                out.write(chunk)
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        if digest != pin["sha256"]:
            sys.exit(f"MMAI archive: SHA-256 {digest}, pinned is {pin['sha256']} - no models added")

        with zipfile.ZipFile(archive) as mod:
            prefix = pin["folder"] + "/models/"
            models = sorted(n for n in mod.namelist() if n.startswith(prefix) and n.endswith(".onnx"))
            kinds = sorted(Path(n).name.split("-")[0] for n in models)
            if kinds != ["attacker", "defender"]:
                sys.exit(f"MMAI archive: expected one attacker and one defender model, found {models}")

            with zipfile.ZipFile(package, "a", compression=zipfile.ZIP_DEFLATED) as pack:
                launchers = [n for n in pack.namelist() if n.lower().endswith("vcmi_launcher.exe")]
                if len(launchers) != 1:
                    sys.exit(f"package: expected one VCMI_launcher.exe, found {launchers}")
                base = launchers[0][: -len("VCMI_launcher.exe")]
                target = base + FOLDER + "/"
                if any(n.startswith(target) for n in pack.namelist()):
                    sys.exit(f"package: {target} exists already")
                for name in models:
                    data = mod.read(name)
                    pack.writestr(target + Path(name).name, data)
                    print(f"added {target + Path(name).name} ({len(data)} bytes, "
                          f"SHA-256 {hashlib.sha256(data).hexdigest()})")
                pack.writestr(target + "README.txt", NOTE.format(url=pin["archive"], sha256=pin["sha256"]).replace("\n", "\r\n"))


if __name__ == "__main__":
    main()
