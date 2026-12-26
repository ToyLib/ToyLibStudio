"""Assemble editable Designer documents with the current module catalog and Lua code."""
import json
from pathlib import Path
import shutil


def create_designer_fixture(root):
    repo = Path(__file__).resolve().parents[2]
    kit = Path("ToyKit/Assets/Behaviors")
    shutil.copytree(repo / kit, root / kit)
    utilities = Path("ToyKit/Assets/Scripts/Utilities")
    shutil.copytree(repo / utilities, root / utilities)
    studio = Path("Game/StarRelay/KitGear")
    shutil.copytree(repo / "tests/fixtures/Designer", root / studio)
    catalog = studio / "Generated/CharacterAPI.json"
    (root / catalog).parent.mkdir()
    api = json.loads((repo / "Game/StarRelay/Generated/CharacterAPI.json").read_text())
    for behavior in api["behaviors"]:
        if behavior["id"] in ("StarRelay.Welcome", "StarRelay.Patrol", "StarRelay.Courier"):
            behavior["script"] = "GameBehaviorScripts/" + behavior["id"].split(".")[1] + ".lua"
    (root / catalog).write_text(json.dumps(api))
    scripts = studio / "Scripts/GameBehaviors"
    (root / scripts).mkdir(parents=True)
    for name in ("Welcome.lua", "Patrol.lua", "Courier.lua"):
        script = scripts / name
        shutil.copyfile(repo / "tests/fixtures/DesignerScripts/Behaviors" / name, root / script)
