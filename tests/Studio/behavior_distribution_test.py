"""Validate candidate manifests and strict package comparisons on disposable files."""
from pathlib import Path
import shutil
import sys
import tempfile

from designer_fixture import create_designer_fixture

repo = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(repo / "tools/Scripts"))
from behavior_distribution import manifest, verify


def exercise(root, scanner):
    """ゲームごとの配布物を一時領域に再現し、依存ファイルの不足を検出できるか確認する。"""
    fixture = root / "fixture"
    create_designer_fixture(fixture)
    for game in ("StarRelay", "OniTaiji"):
        source = fixture if game == "StarRelay" else repo
        report = manifest(source, game, scanner)
        assert not report["diagnostics"], report["diagnostics"]
        package = root / game
        for name in report["files"]:
            (package / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source / name, package / name)
        assert not verify(package, report["files"])
        catalog = Path(f"Game/{game}/KitGear/Generated/CharacterAPI.json")
        assert not (package / catalog).parent.exists()
        # Recreate the authoring workspace for the following inventory checks.
        (package / catalog).parent.mkdir()
        shutil.copyfile(source / catalog, package / catalog)
        assert manifest(package, game, scanner) == dict(report, excludedScripts=[])
        if game == "OniTaiji":
            graph = "Game/OniTaiji/KitGear/StateGraphs/Momotaro.json"
            (package / graph).unlink(missing_ok=True)
            native = manifest(package, game, scanner)
            assert not native["diagnostics"], native["diagnostics"]
            assert set(native["files"]) == set(report["files"]) - {graph}
            patch = "Game/OniTaiji/KitGear/BehaviorOverrides/Momotaro.json"
            (package / patch).parent.mkdir(exist_ok=True)
            (package / patch).write_text('{"version":1,"graph":"Momotaro","states":{"Battle":{"implementation":"Lua"}}}')
            edited = manifest(package, game, scanner)
            assert not edited["diagnostics"] and patch in edited["files"]
            (package / patch).write_text('{"version":1,"graph":"Momotaro","states":{"Battle":{"transitions":[]}}}')
            try:
                manifest(package, game, scanner)
                raise AssertionError("Structural edit in BehaviorOverrides")
            except ValueError as error:
                assert "Invalid override state" in str(error)

    project = root / "StarRelay"
    guide = project / "Game/StarRelay/KitGear/Characters/Guide.json"
    nested = guide.parent / "Party/Guide.json"
    nested.parent.mkdir()
    guide.rename(nested)
    scripts = project / "Game/StarRelay/Scripts/Behaviors"
    kit = project / "ToyKit/Assets/Behaviors"
    # The active Courier is native. The registered Lua alternative can still import modules.
    courier = scripts / "Courier.lua"
    courier.write_text("""-- require("Comment")
local example = [=[require("String")]=]
local a = require -- literal
  ("Shared")
local b = require 'Shared'
""" + courier.read_text())
    (scripts / "Shared.lua").write_text("return require [[Leaf]]")
    leaf = scripts / "Leaf.lua"
    leaf.write_text("return {}")
    (kit / "Idle.lua").write_text('local a = require("Shared")\n' + (kit / "Idle.lua").read_text())
    (kit / "Shared.lua").write_text("return {}")
    (scripts / "Unused.lua").write_text("return {}")

    def inspect():
        return manifest(project, "StarRelay", scanner)

    duplicate = project / "Game/StarRelay/KitGear/Scripts/Behaviors/Courier.json"
    duplicate.parent.mkdir(parents=True)
    duplicate.write_text('{"version":1,"id":"StarRelay.Courier"}')
    try:
        inspect()
        raise AssertionError("Duplicate C++ and JSON registration")
    except ValueError as error:
        assert "Duplicate Lua behavior" in str(error)
    duplicate.unlink()

    report = inspect()
    assert not report["diagnostics"], report["diagnostics"]
    assert nested.relative_to(project).as_posix() in report["files"]
    assert len([e for e in report["modules"] if not e["module"].startswith("ToyKit.Utilities.")]) == 4
    utilities = Path("ToyKit/Assets/Scripts/Utilities")
    timer = utilities / "Timer.lua"
    assert any(edge["script"] == (utilities / "Cooldown.lua").as_posix() and
               edge["target"] == timer.as_posix() for edge in report["modules"])
    original = (project / timer).read_bytes()
    (project / timer).unlink()
    assert any(e["code"] == "missing-module" and e["target"] == timer.as_posix()
               for e in inspect()["diagnostics"])
    assert any(e["code"] == "missing-file" and e["file"] == timer.as_posix()
               for e in verify(project, report["files"]))
    (project / timer).write_text('return require("ToyKit.Utilities.Cooldown")')
    assert any(e["code"] == "circular-require" for e in inspect()["diagnostics"])
    assert any(e["code"] == "stale-file" and e["file"] == timer.as_posix()
               for e in verify(project, report["files"]))
    (project / timer).write_bytes(original)
    for file in (leaf, scripts / "Shared.lua", kit / "Shared.lua"):
        assert file.relative_to(project).as_posix() in report["files"]
    assert report["excludedScripts"] == ["Game/StarRelay/Scripts/Behaviors/Unused.lua"]
    leaf.write_text("""require('Shared')
require(name)
require('Bad.Path')
require('Missing')
require("Shared" .. suffix)
""")
    assert [(d["line"], d["code"]) for d in inspect()["diagnostics"]] == [
        (1, "circular-require"), (2, "dynamic-require"), (3, "invalid-module"),
        (4, "missing-module"), (5, "dynamic-require")]
    courier.unlink()
    foreign = project / "Game/OniTaiji/KitGear/Characters/Momotaro.json"
    foreign.parent.mkdir(parents=True)
    foreign.write_text("{}")
    assert {(d["code"], Path(d["file"]).name) for d in verify(project, report["files"])} == {
        ("missing-file", "Courier.lua"), ("stale-file", "Leaf.lua"),
        ("unexpected-file", "Unused.lua"), ("unexpected-file", "Momotaro.json"),
        ("unexpected-file", "CharacterAPI.json")}


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        exercise(Path(scratch), sys.argv[1])
