"""Inventory direct v12 StateGraph dependencies. Never execute project Lua."""
import argparse
import json
from pathlib import Path


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def definitions(folder):
    result = {}
    for path in sorted(folder.glob("*.json")):
        data = read(path)
        if data["id"] != path.stem:
            raise ValueError(f"ID mismatch: {path}")
        result[path.stem] = data
    if not result:
        raise ValueError(f"No definitions in {folder}")
    return result


def inventory(root, game):
    base = root / "Game" / game
    studio = base / "Studio"
    kit = root / "ToyKit/Assets/Behaviors"
    api = read(studio / "Generated/CharacterAPI.json")
    if api["game"] != game or api["version"] != 1:
        raise ValueError(f"Wrong CharacterAPI for {game}")
    native = {item["id"]: item for item in api["behaviors"]}
    actions = {item["id"] for item in api["actions"]}
    player_only = {item["id"] for item in api["actions"] if item.get("playerOnly")}
    conditions = set(api["conditions"])
    graphs = definitions(studio / "StateGraphs")
    characters = definitions(studio / "Characters")
    scripts = {}
    if not kit.is_dir():
        raise ValueError(f"Missing Kit presets: {kit}")
    for path in sorted(kit.glob("*.json")):
        spec = read(path)
        if spec["id"] != "ToyKit.Preset." + path.stem:
            raise ValueError(f"Invalid preset ID: {path}")
        scripts[spec["id"]] = (path, path.with_suffix(".lua"), spec)
    for name, spec in definitions(studio / "LuaBehaviors").items():
        script = Path(spec["script"])
        if (name.startswith("ToyKit.Preset.") or not script.parts or script.parts[0] != "Scripts"
                or ".." in script.parts or script.suffix != ".lua"):
            raise ValueError(f"Invalid game Lua entry: {game}/{name}")
        scripts[name] = (studio / "LuaBehaviors" / (name + ".json"), base / "Assets" / script, spec)

    def relative(path):
        if path.is_symlink() or not path.is_file() or root.resolve() not in path.resolve().parents:
            raise ValueError(f"Missing or invalid file: {path}")
        return path.relative_to(root).as_posix()

    users = {key: [] for key in graphs}
    for name, actor in characters.items():
        if actor["version"] != 12 or actor.get("stateGraph") not in graphs:
            raise ValueError(f"Expected v12 character with a graph: {game}/{name}")
        users[actor["stateGraph"]].append(name)

    equipped = {name: set() for name in characters}
    used = set()
    rows = []
    for name, graph in graphs.items():
        rules = sorted({rule["condition"] for rule in graph["transitions"]})
        if set(rules) - conditions:
            raise ValueError(f"{game}/{name}: unknown transition condition")
        states = []
        for state in graph["states"]:
            key = state["behavior"]
            language = state.get("implementation", "C++")
            entry = {"state": state["id"], "behavior": key, "implementation": language}
            if language == "Lua" and key in scripts:
                manifest, script, spec = scripts[key]
                entry.update(declaration=relative(manifest), script=relative(script))
                if users[name]:
                    used.add(key)
            elif language == "C++" and key in native:
                spec = native[key]
            else:
                raise ValueError(f"{game}/{name}: unresolved {language} behavior {key}")
            required = spec.get("requiredActions", native.get(key, {}).get("requiredActions"))
            if required is None or set(required) - actions:
                raise ValueError(f"{game}/{name}: invalid action dependencies for {key}")
            for actor in users[name]:
                if characters[actor]["role"] != "Player" and player_only.intersection(required):
                    raise ValueError(f"{game}/{actor}/{state['id']}: player-only action in {key}")
                equipped[actor].update(required)
            entry["requiredActions"] = sorted(required)
            states.append(entry)
        rows.append({"graph": relative(studio / "StateGraphs" / (name + ".json")),
                     "characters": users[name], "conditions": rules, "states": states})

    # The registry scans every declaration, including optional implementations.
    extra = [{"behavior": key, "declaration": relative(manifest), "script": relative(path)}
             for key, (manifest, path, _) in sorted(scripts.items()) if key not in used]
    declared = {path for _, path, _ in scripts.values()}
    unbound = sorted(relative(path) for path in (base / "Assets/Scripts").rglob("*.lua")
                     if path not in declared)
    return {"game": game, "graphs": rows, "registeredOutsideAssignedGraphs": extra,
            "scriptsWithoutDeclaration": unbound,
            "catalog": relative(studio / "Generated/CharacterAPI.json"),
            "characters": [{"file": relative(studio / "Characters" / (key + ".json")),
                            "actions": sorted(equipped[key])} for key in characters]}


def verify_package(source, package, games):
    groups = {"ToyKit/Assets/Behaviors": ("*.lua", "*.json")}
    for game in games:
        for folder in ("Characters", "StateGraphs", "LuaBehaviors"):
            groups[f"Game/{game}/Studio/{folder}"] = ("*.json",)
        groups[f"Game/{game}/Assets/Scripts"] = ("*.lua",)
        groups[f"Game/{game}/Studio/Generated"] = ("CharacterAPI.json", "BehaviorAPI.lua")
    for folder, patterns in groups.items():
        def files(root):
            return {p.relative_to(root) for pattern in patterns for p in (root / folder).rglob(pattern)}
        expected, actual = files(source), files(package)
        if expected != actual:
            raise ValueError(f"Missing or unexpected files: {sorted(map(str, expected ^ actual))}")
        for path in sorted(expected):
            shipped = package / path
            if shipped.is_symlink() or shipped.read_bytes() != (source / path).read_bytes():
                raise ValueError(f"Stale behavior asset: {path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", choices=["OniTaiji", "StarRelay"])
    parser.add_argument("--package", type=Path, help="Compare a runtime directory against the source")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    games = [args.game] if args.game else ["OniTaiji", "StarRelay"]
    data = {"version": 1, "scope": "direct-state-dependencies",
            "games": [inventory(root, game) for game in games]}
    if args.package:
        verify_package(root, args.package, games)
    text = json.dumps(data, indent=2, ensure_ascii=False)
    if args.output:
        args.output.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
