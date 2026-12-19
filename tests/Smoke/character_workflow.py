"""Run after building GameplaySmoke. Work only on temporary copies of runtime data."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile


def run(executable, backend):
    base = executable.parent
    with tempfile.TemporaryDirectory(prefix="ToyWorkflow-") as tmp:
        root = Path(tmp)
        (root / ".workflow-scratch").touch()
        for folder in ("ToyLib", "ToyKit", "Game/Settings", "Game/OniTaiji", "Game/StarRelay"):
            shutil.copytree(base / folder, root / folder, ignore=shutil.ignore_patterns("*.bak*"))
        project = root / "Game/OniTaiji/Studio"
        originals = {file: file.read_bytes() for file in (project / "Characters").glob("*.json")}
        subprocess.run([executable, backend, "--workflow-write"], cwd=root, check=True)
        layout = project / "Scenes/Field/Layout.json"
        data = json.loads(layout.read_text(encoding="utf-8"))
        if data["player"]["type"] != "Toby":
            raise ValueError("Expected Toby in Field")
        data["player"]["type"] = "TrialHero"
        next(n for n in data["npcs"] if n["type"] == "Noriko")["type"] = "TrialGuide"
        data["companions"].append({"type": "TrialFollower", "position": [-3, 0, 0], "onTop": True})
        layout.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
        subprocess.run([executable, backend, "--workflow-read"], cwd=root, check=True)
        for file, content in originals.items():
            if file.read_bytes() != content:
                raise ValueError(f"Original character changed: {file.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("backend", choices=["GL", "VK"])
    args = parser.parse_args()
    run(args.executable.resolve(strict=True), args.backend)
