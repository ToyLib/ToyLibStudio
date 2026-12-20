"""Run after building GameplaySmoke. Work only on temporary copies of runtime data."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check_package(base):
    tool = Path(__file__).resolve().parents[2] / "tools/Scripts/behavior_inventory.py"
    report = subprocess.check_output([sys.executable, tool, "--package", base])
    for item in json.loads(report)["games"]:
        print(f"{item['game']}: verified {len(item['graphs'])} graphs and behavior assets", flush=True)


def profile_field(root, executable, backend, project, layout, data):
    # Keep every instance in Watch so population is independent of player distance.
    guide = project / "StateGraphs/TrialGuide.json"
    npc = json.loads(guide.read_text(encoding="utf-8"))
    watch = next(s for s in npc["states"] if s["id"] == "Watch")
    npc.update(initial="Watch", states=[watch], transitions=[])
    guide.write_text(json.dumps(npc), encoding="utf-8")
    other = [n for n in data["npcs"] if n["type"] != "TrialGuide"]
    for count in (0, 1, 16, 64):
        data["npcs"] = other + [
            {"type": "TrialGuide", "position": [-30 + 3 * (i % 8), 3, 10 + 3 * (i // 8)]}
            for i in range(count)
        ]
        layout.write_text(json.dumps(data), encoding="utf-8")
        (root / ".workflow-profile").write_text(str(count), encoding="ascii")
        subprocess.run([executable, backend, "--workflow-read"], cwd=root, check=True)


def run(executable, backend, profile=False):
    base = executable.parent
    check_package(base)
    with tempfile.TemporaryDirectory(prefix="ToyWorkflow-") as tmp:
        root = Path(tmp)
        (root / ".workflow-scratch").touch()
        for folder in ("ToyLib", "ToyKit", "Game/Settings", "Game/OniTaiji", "Game/StarRelay"):
            shutil.copytree(base / folder, root / folder, ignore=shutil.ignore_patterns("*.bak*"))
        project = root / "Game/OniTaiji/Studio"
        originals = {file: file.read_bytes()
                     for game in ("OniTaiji", "StarRelay")
                     for folder in ("Studio/Characters", "Studio/StateGraphs", "Studio/BehaviorOverrides",
                                    "Studio/Scripts/Behaviors", "Scripts/Behaviors")
                     for file in (root / "Game" / game / folder).rglob("*")
                     if file.is_file()}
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
        if profile:
            profile_field(root, executable, backend, project, layout, data)
        if (root / "Game/StarRelay/Studio").exists():
            raise ValueError("Character workflow created Studio in StarRelay")
        for file, content in originals.items():
            if file.read_bytes() != content:
                raise ValueError(f"Original behavior asset changed: {file.relative_to(root)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("backend", choices=["GL", "VK", "check-package"])
    parser.add_argument("--profile", action="store_true")
    args = parser.parse_args()
    executable = args.executable.resolve(strict=True)
    if args.backend == "check-package":
        check_package(executable.parent)
    else:
        run(executable, args.backend, args.profile)
