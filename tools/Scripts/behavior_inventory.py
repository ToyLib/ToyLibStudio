"""Inventory direct native and v17 StateGraph dependencies. Never execute project Lua."""
import argparse
import copy
import json
import math
import os
import re
import subprocess
import sys
from pathlib import Path


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def definitions(folder, *, recursive=False, match_stem=True, allow_empty=False):
    result = {}
    for path in sorted(folder.glob("**/*.json" if recursive else "*.json")):
        data = read(path)
        if match_stem and data["id"] != path.stem:
            raise ValueError(f"ID mismatch: {path}")
        if data["id"] in result:
            raise ValueError(f"Duplicate ID: {path}")
        result[data["id"]] = (path, data)
    if not result and not allow_empty:
        raise ValueError(f"No definitions in {folder}")
    return result


def project_paths(tool, root, game):
    """Use the same settings validation and directory mappings as CharacterAPI."""
    base = root / "Game" / game
    data = subprocess.check_output([tool, base, "--paths"], text=True)
    return {key: Path(os.path.normpath(base / value)) for key, value in json.loads(data).items()}


def inventory(root, game, dirs, scanner=None):
    """キャラクター定義から振る舞いとスクリプトの参照をたどり、公開 API との不整合を報告する。"""
    kit = dirs["StandardBehaviors"]
    catalog = dirs["CharacterAPI"]
    api = read(catalog)
    if api["game"] != game or api["version"] != 2:
        raise ValueError(f"Wrong CharacterAPI for {game}")
    native = {item["id"]: item for item in api["behaviors"]}
    actions = {item["id"] for item in api["actions"]}
    player_only = {item["id"] for item in api["actions"] if item.get("playerOnly")}
    conditions = set(api["conditions"])
    graphs = definitions(dirs["StateGraphs"], allow_empty=True)
    for key, graph in api.get("stateGraphs", {}).items():
        if graph["id"] != key or graph["version"] != 1:
            raise ValueError(f"Invalid native graph: {game}/{key}")
        if key in graphs:
            raise ValueError(f"StateGraph JSON conflicts with C++: {game}/{key}")
        graphs[key] = (None, graph)
    assignments = api.get("assignments", {})
    characters = definitions(dirs["Characters"], recursive=True, allow_empty=bool(assignments))
    scripts = {}
    if not kit.is_dir():
        raise ValueError(f"Missing Kit presets: {kit}")
    for path in sorted(kit.glob("*.json")):
        spec = read(path)
        if spec["id"] != "ToyKit.Preset." + path.stem:
            raise ValueError(f"Invalid preset ID: {path}")
        scripts[spec["id"]] = (path, path.with_suffix(".lua"), spec)
    directory = dirs["BehaviorScripts"]
    game_scripts = dirs["GameBehaviorScripts"]
    for name, spec in native.items():
        if "script" not in spec:
            continue
        script = spec["script"]
        filename = script.removeprefix("GameBehaviorScripts/")
        if (not filename.endswith(".lua") or filename.startswith(".")
                or any(c in filename for c in "/\\:\0") or name in scripts):
            raise ValueError(f"Invalid registered Lua script: {game}/{name}")
        folder = game_scripts if filename != script else directory
        scripts[name] = (None, folder / filename, spec)
    for name, (manifest, spec) in definitions(directory, match_stem=False, allow_empty=True).items():
        if name in scripts:
            raise ValueError(f"Duplicate Lua behavior: {game}/{name}")
        if not name or name.startswith("ToyKit.Preset.") or "script" in spec or spec["version"] != 1:
            raise ValueError(f"Invalid game Lua entry: {game}/{name}")
        scripts[name] = (manifest, manifest.with_suffix(".lua"), spec)

    def relative(path):
        if path.is_symlink() or not path.is_file() or root.resolve() not in path.resolve().parents:
            raise ValueError(f"Missing or invalid file: {path}")
        return path.relative_to(root).as_posix()

    def requirements(key, spec):
        # Lua alternatives to C++ behaviors inherit their native contract.
        if key in native:
            return native[key]["requiredActions"]
        return spec.get("requiredActions", [] if "actionSlots" in spec else None)

    def resolve_slots(key, spec, state):
        slots = native.get(key, spec).get("actionSlots", {})
        overrides = state.get("actionBindings", {})
        if not isinstance(overrides, dict) or overrides.keys() - slots.keys():
            raise ValueError(f"{game}/{key}: unknown action binding")
        ids = set()
        for name, slot in slots.items():
            action = overrides.get(name, slot.get("default", ""))
            if not isinstance(action, str) or (not action and slot.get("required", True)):
                raise ValueError(f"{game}/{key}: invalid action slot {name}")
            if action:
                ids.add(action)
        return ids

    roles = {name: actor["role"] for name, (_, actor) in characters.items()}
    skills = {name: {a["id"] for a in actor.get("actionDefinitions", [])}
              for name, (_, actor) in characters.items()}
    for name, actor in api.get("nativeCharacters", {}).items():
        if name not in characters:
            roles[name] = actor["role"]
            skills[name] = set(actor["actions"])
    known = actions.union(*skills.values())

    def available(graph):
        # A shared graph must work for every character that uses it.
        actors = users.get(graph, [])
        if not actors:
            return known
        return actions | set.intersection(*(skills.get(actor, set()) for actor in actors))

    users = {key: [] for key in graphs}
    # C++ のみのキャラクターは割り当てから追跡する。Role は実際の CharacterDesc で検証する。
    bindings = dict(assignments)
    for name, (_, actor) in characters.items():
        if actor["version"] != 17 or "movement" in actor:
            raise ValueError(f"Expected v17 character: {game}/{name}")
        agent = actor["role"] in ("NPC", "Enemy", "Companion")
        speed = actor.get("turnSpeedDegPerSec")
        if agent != ("turnSpeedDegPerSec" in actor) or (
            agent and (type(speed) not in (int, float) or not math.isfinite(speed) or speed < 0)
        ):
            raise ValueError(f"Invalid turnSpeedDegPerSec: {game}/{name}")
        if actor["role"] == "None" and name not in assignments and "stateGraph" not in actor:
            continue  # An unassigned editor document has no runtime behavior to audit.
        bindings.setdefault(name, actor.get("stateGraph"))
        if bindings[name] not in graphs:
            raise ValueError(f"Expected v17 character with a graph: {game}/{name}")
    overrides = {}
    for name, key in sorted(bindings.items()):
        if name in assignments and key not in api.get("stateGraphs", {}):
            raise ValueError(f"Missing C++ StateGraph: {game}/{name}")
        patch = dirs["BehaviorOverrides"] / f"{name}.json"
        if key in api.get("stateGraphs", {}) and patch.exists():
            path = relative(patch)
            delta = read(patch)
            if set(delta) != {"version", "graph", "states"} or delta["version"] != 1 or not isinstance(delta["states"], dict):
                raise ValueError(f"Invalid overrides: {path}")
            if delta["graph"] == key:
                graph = copy.deepcopy(graphs[key][1])
                states = {row["id"]: row for row in graph["states"]}
                for state, changes in delta["states"].items():
                    if state not in states or not isinstance(changes, dict) or set(changes) - {"behavior", "implementation", "parameters", "parameterSchema", "actionBindings", "signalBindings"}:
                        raise ValueError(f"Invalid override state: {path}/{state}")
                    row = states[state]
                    for field, value in changes.items():
                        if field != "parameters":
                            row[field] = value
                        else:
                            for param, number in value.items():
                                args = row.setdefault("parameters", {})
                                if number is None:
                                    args.pop(param, None)
                                else:
                                    args[param] = number
                key = f"{key}@{name}"
                graphs[key] = (None, graph)
                users[key] = []
                overrides[key] = path
        users[key].append(name)

    diagnostics = []
    references = {key: [] for key in scripts}
    equipped = {name: set() for name in bindings}
    used = set()
    rows = []
    for name, (graph_file, graph) in graphs.items():
        rules, events = set(), set()
        for rule in graph["transitions"]:
            if ("condition" in rule) == ("event" in rule):
                raise ValueError(f"{game}/{name}: expected condition or event")
            if "event" in rule:
                if not re.fullmatch(r"[A-Z][A-Za-z0-9]*[.][A-Z][A-Za-z0-9]*", rule["event"]):
                    raise ValueError(f"{game}/{name}: invalid transition event")
                events.add(rule["event"])
            elif rule["condition"] in conditions:
                rules.add(rule["condition"])
            else:
                raise ValueError(f"{game}/{name}: unknown transition condition")
        states = []
        for state in graph["states"]:
            key = state["behavior"]
            language = state.get("implementation", "C++")
            entry = {"state": state["id"], "behavior": key, "implementation": language}
            if language == "Lua" and key in scripts:
                manifest, script, spec = scripts[key]
                entry.update(declaration=relative(manifest) if manifest else None, script=relative(script))
                references[key].append((name, state["id"], state))
                if users[name]:
                    used.add(key)
            elif language == "C++" and key.startswith("ToyKit.Preset.") and key in scripts and scripts[key][2].get("native"):
                manifest, _, spec = scripts[key]
                entry.update(declaration=relative(manifest))
            elif language == "C++" and key in native and not native[key].get("luaOnly"):
                spec = native[key]
            else:
                raise ValueError(f"{game}/{name}: unresolved {language} behavior {key}")
            signals = state.get("signalBindings", {})
            if signals:
                if not isinstance(signals, dict) or signals.keys() - native.get(key, spec).get("signalSlots", {}).keys():
                    raise ValueError(f"{game}/{name}: invalid signal bindings")
                events.update(signals.values())
                entry["signalBindings"] = signals
            required = requirements(key, spec)
            # The audit below reports all Lua errors together, including unused declarations.
            audit = scanner and language == "Lua"
            if audit and required is None:
                required = []
            if required is not None:
                required = set(required) | resolve_slots(key, spec, state)
            if not audit and (required is None or set(required) - available(name)):
                raise ValueError(f"{game}/{name}: invalid action dependencies for {key}")
            for actor in users[name]:
                if not audit and actor in roles and roles[actor] != "Player" and player_only.intersection(required):
                    raise ValueError(f"{game}/{actor}/{state['id']}: player-only action in {key}")
                equipped[actor].update(required)
            entry["requiredActions"] = sorted(required)
            states.append(entry)
        rows.append({"graph": relative(graph_file) if graph_file else None,
                     **({"nativeId": graph["id"]} if not graph_file else {}),
                     **({"override": overrides[name]} if name in overrides else {}),
                     "characters": users[name], "conditions": sorted(rules), "events": sorted(events), "states": states})

    # The registry scans every declaration, including optional implementations.
    extra = [{"behavior": key, "declaration": relative(manifest) if manifest else None, "script": relative(path)}
             for key, (manifest, path, _) in sorted(scripts.items()) if key not in used]
    if scanner:
        sources = {key: path.read_text(encoding="utf-8") for key, (_, path, _) in scripts.items()}
        result = subprocess.run([scanner], input=json.dumps(sources), text=True,
                                stdout=subprocess.PIPE, check=True)
        scans = json.loads(result.stdout)
        for key, (manifest, path, spec) in sorted(scripts.items()):
            usage = scans[key]
            required = requirements(key, spec)
            declared_ids = set(required or [])
            found = set(usage["actions"])
            dynamic = usage["dynamicLines"]
            slots = native.get(key, spec).get("actionSlots", {})
            for graph, state_id, row in references[key] or [(None, None, {})]:
                bound = resolve_slots(key, spec, row) if graph is not None else {
                    s["default"] for s in slots.values() if s.get("default")}
                def report(code, severity="error", **details):
                    diagnostics.append(dict(severity=severity, code=code, behavior=key,
                                            script=relative(path), declaration=relative(manifest) if manifest else None,
                                            graph=graph, state=state_id, **details))

                if manifest and key in native and "requiredActions" in spec:
                    report("duplicate-contract")
                if required is None:
                    report("missing-declaration")
                for slot in sorted(set(usage["slots"]) - slots.keys()):
                    report("undeclared-slot", slot=slot)
                for slot in sorted(set(usage["signalSlots"]) - native.get(key, spec).get("signalSlots", {}).keys()):
                    report("undeclared-signal-slot", slot=slot)
                if usage["dynamicSlotLines"]:
                    report("dynamic-slot", lines=usage["dynamicSlotLines"])
                if dynamic:
                    report("dynamic-request", "review", lines=dynamic, annotated=usage["annotated"])
                for action in sorted(found - declared_ids):
                    report("undeclared-action", action=action)
                for action in sorted(declared_ids - found):
                    # A computed request may still consume the declared action.
                    report("unused-declaration", "review" if dynamic else "error", action=action)
                for action in sorted((declared_ids | found | bound) - available(graph)):
                    report("unknown-action", action=action)
                for actor in users.get(graph, []):
                    if actor in roles and roles[actor] != "Player":
                        for action in sorted((declared_ids | found | bound) & player_only):
                            report("player-only", action=action, character=actor,
                                   role=roles[actor])
    declared = {path for _, path, _ in scripts.values()}
    unbound = sorted(relative(path) for folder in (directory, game_scripts) for path in folder.rglob("*.lua")
                     if path not in declared)
    return {"game": game, "graphs": rows, **({"diagnostics": diagnostics} if scanner else {}), "registeredOutsideAssignedGraphs": extra,
            "scriptsWithoutDeclaration": unbound,
            "catalog": relative(catalog),
            "characters": [{"file": relative(characters[key][0]) if key in characters else None,
                            "id": key, "actions": sorted(actions)} for key, actions in sorted(equipped.items())]}


def verify_runtime_dir(source, runtime_dir, projects, tool):
    groups = {}
    patterns = {"Characters": ("*.json",), "StateGraphs": ("*.json",), "BehaviorOverrides": ("*.json",),
                "BehaviorScripts": ("*.lua", "*.json"), "GameBehaviorScripts": ("*.lua",),
                "StandardBehaviors": ("*.lua", "*.json"), "StandardUtilities": ("*.lua",)}
    for game, dirs in projects.items():
        runtime = project_paths(tool, runtime_dir, game)
        for key in (*patterns, "CharacterAPI", "BehaviorAPI"):
            relative = dirs[key].relative_to(source)
            if runtime[key] != runtime_dir / relative:
                raise ValueError(f"Different directory settings: {game}/{key}")
            if key in patterns:
                groups.setdefault(relative, set()).update(patterns[key])
            else:
                groups.setdefault(relative.parent, set()).add(relative.name)
    for folder, patterns in groups.items():
        def files(root):
            return {p.relative_to(root) for pattern in patterns for p in (root / folder).rglob(pattern)}
        expected, actual = files(source), files(runtime_dir)
        if expected != actual:
            raise ValueError(f"Missing or unexpected files: {sorted(map(str, expected ^ actual))}")
        for path in sorted(expected):
            runtime_file = runtime_dir / path
            if runtime_file.is_symlink() or runtime_file.read_bytes() != (source / path).read_bytes():
                raise ValueError(f"Stale behavior asset: {path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    samples = ["OniTaiji", "StarRelay", "StarRelayGear"]
    parser.add_argument("--game", choices=samples)
    parser.add_argument("--character-api", type=Path, help="CharacterAPI executable for project paths")
    parser.add_argument("--scanner", type=Path, help="Audit Lua sources with the LuaActionScan executable")
    parser.add_argument("--runtime-dir", type=Path, help="Compare a runtime directory against the source")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    games = [args.game] if args.game else samples
    tool = args.character_api
    if not tool:
        directory = args.scanner.parent if args.scanner else None
        name = "CharacterAPI.exe" if os.name == "nt" else "CharacterAPI"
        tool = (directory / name).resolve() if directory else name
    projects = {game: project_paths(tool, root, game) for game in games}
    data = {"version": 1, "scope": "direct-state-dependencies",
            "games": [inventory(root, game, dirs, args.scanner) for game, dirs in projects.items()]}
    if args.runtime_dir:
        verify_runtime_dir(root, args.runtime_dir, projects, tool)
    text = json.dumps(data, indent=2, ensure_ascii=False)
    if args.output:
        args.output.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    failed = False
    for game in data["games"]:
        for issue in game.get("diagnostics", []):
            print(game["game"], json.dumps(issue, ensure_ascii=False), file=sys.stderr)
            failed |= issue["severity"] == "error"
    sys.exit(1 if failed else 0)
