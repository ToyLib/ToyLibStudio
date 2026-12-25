"""Regression checks for staging and replacing standalone runtime data without a GPU."""
import json
from pathlib import Path
import sys
import tempfile

repo = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(repo / "tools/Scripts"))
from behavior_inventory import inventory
from package_game import copy_resources, manifest, publish, verify


def exercise(root):
    output = root / "game"
    output.mkdir()
    for game in ("StarRelay", "OniTaiji"):
        data = manifest(repo, game, Path(sys.argv[1]))
        assert not data["diagnostics"]
        with tempfile.TemporaryDirectory(dir=root) as scratch:
            stage = Path(scratch) / "new"
            stage.mkdir()
            copy_resources(repo, stage, game, data, "GL")
            assert (stage / "ToyKit/Assets/Templates/Captures/Mirror.json").is_file()
            assert not (stage / "ToyKit/Assets/Scripts/Templates").exists()
            for name in ("Timer", "Cooldown", "Random", "Distance", "ActionWait"):
                path = f"ToyKit/Assets/Scripts/Utilities/{name}.lua"
                assert path in data["files"] and (stage / path).read_bytes() == (repo / path).read_bytes()
            if game == "OniTaiji":
                assert (stage / "Game/OniTaiji/KitGear/Captures/FieldMirror.json").is_file()
                assert (stage / "Game/OniTaiji/KitGear/Scripts/Projectiles/HealSpiral.lua").is_file()
            if game == "StarRelay":
                report = inventory(repo, game)
                actors = {row["id"]: row for row in report["characters"]}
                assert set(actors) == {"Master", "Toby"}
                assert all(row["file"] is None for row in actors.values())
                assert "ToyKit.FaceTarget" in actors["Master"]["actions"]
                assert "StarRelay.Magnet" in actors["Toby"]["actions"]
                assert not (stage / "Game/StarRelay/KitGear").exists()
                scripts = stage / "Game/StarRelay/Scripts/Behaviors"
                assert {p.name for p in scripts.iterdir()} == {"Courier.lua", "Welcome.lua", "Patrol.lua"}
            assert not list(stage.rglob("*.bak*"))
            assert not list(stage.rglob("BehaviorAPI.lua"))
            assert not list(stage.rglob("CharacterAPI.json"))
            assert not (stage / "Tools").exists()
            assert not (stage / "ToyProjectRoot.txt").exists()
            for name in ("Renderer_Settings.json", "InputConfig.json"):
                assert (stage / "Game/Settings/System" / name).read_bytes() == (repo / "ToyLib/Settings" / name).read_bytes()
            assert {p.name for p in (stage / "Game").iterdir()} == {"Settings", game}
            for folder in ("Game/Settings/System", "ToyLib/Settings"):
                settings = json.loads((stage / folder / "Application_Settings.json").read_text())
                assert not settings["developerMode"]["enabled"]
            # Refuse to replace an unrelated directory or a different game.
            if game == "StarRelay":
                (output / "unrelated").touch()
            try:
                publish(stage, output, game)
                raise AssertionError("unexpected overwrite")
            except ValueError:
                pass
            if game == "StarRelay":
                (output / "unrelated").unlink()
            else:
                output = root / game
            publish(stage, output, game)
            folder = "Scripts" if game == "StarRelay" else "KitGear/Scripts"
            stale = output / "Game" / game / folder / "Behaviors/Obsolete.lua"
            stale.touch()
            replacement = Path(scratch) / "next"
            replacement.mkdir()
            copy_resources(repo, replacement, game, data, "GL")
            publish(replacement, output, game)
            assert not stale.exists()
            assert not verify(output, data["files"])


with tempfile.TemporaryDirectory() as scratch:
    exercise(Path(scratch))
