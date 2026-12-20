"""Run the two distributions and their gameplay probes outside the checkout."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
import tempfile

repo = Path(__file__).resolve().parents[2]
build = Path(sys.argv[1]).resolve()
probes = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else build
suffix = ".exe" if sys.platform == "win32" else ""


def run(command, cwd, expected, standalone=False):
    if sys.platform == "darwin":
        # Refuse access even if a compiled-in source or build path exists.
        profile = f'(version 1)(allow default)(deny file-read* (subpath {json.dumps(str(repo))}))'
        if standalone:
            profile += '(deny file-read* (subpath "/opt/homebrew"))'
        command = ["sandbox-exec", "-p", profile, *command]
    result = subprocess.run(command, cwd=cwd, timeout=60, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, errors="replace")
    if result.returncode or expected not in result.stdout:
        raise RuntimeError(f"{command[-2:]} exited {result.returncode}\n{result.stdout[-3500:]}")
    print(expected, flush=True)


for game, probe in (("StarRelay", "StarRelaySmoke"), ("OniTaiji", "GameplaySmoke")):
    with tempfile.TemporaryDirectory() as scratch:
        temp = Path(scratch)
        package = temp / game
        shutil.copytree(build / "standalone" / game, package)
        assert not (package / "Game" / game / "Studio/Generated").exists()
        print(game, flush=True)
        run([package / (game + suffix), "--smoke"], temp, "Standalone game stopped cleanly", True)
        if game == "OniTaiji":
            # Exercise the linked fallback without the graph file or any generated catalog.
            graph = package / "Game/OniTaiji/Studio/StateGraphs/Toby.json"
            graph.unlink(missing_ok=True)
            scripts = package / "Game/OniTaiji/Studio/Scripts/Behaviors"
            alternatives = list(scripts.glob("Toby_*"))
            for script in alternatives:
                script.rename(temp / script.name)
            run([package / (game + suffix), "--smoke"], temp, "Standalone game stopped cleanly", True)
            assert not graph.exists()
            # The subsequent Designer probe also exercises Lua switching.
            for script in alternatives:
                (temp / script.name).rename(script)
        test = temp / (probe + suffix)
        shutil.copy2(probes / test.name, test)
        config = package / "Game/Settings/System/Application_Settings.json"
        settings = json.loads(config.read_text(encoding="utf-8"))
        assert not settings["developerMode"]["enabled"]
        run([test, settings["renderer_backend"]], package, probe + " passed")
