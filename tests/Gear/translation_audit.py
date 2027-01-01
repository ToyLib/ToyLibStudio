"""Audit Gear's literal translations, including labels supplied by shortcut/audio tables."""
import ast
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "ToyKitGear/include/GearUI/TextJa.inc"
STRING = r'"(?:[^"\\\n]|\\.)*"'
TOKEN = re.compile(r'R"([a-zA-Z0-9_]*)\(.*?\)\1"|//[^\n]*|/\*.*?\*/|' + STRING + r"|'(?:[^'\\\n]|\\.)*'", re.S)
CALL = re.compile(r'\b(Tr|Label|Items)\s*\(\s*((?:' + STRING + r'\s*)+)\)')
FORMAT = re.compile(r'%%|%[-+#0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|ll|[hljztL])?[diuoxXfFeEgGaAcspn]')


def sources():
    for folder in ("Studio", "ToyKitGear/Apps", "ToyKitGear/include", "ToyKitGear/src"):
        for path in (ROOT / folder).rglob("*"):
            if path.suffix in {".h", ".cpp", ".hpp", ".inl", ".mm", ".inc"} and path != TABLE:
                yield path
    # DebugMonitor, Behavior Designer and AudioPanel translate these names at runtime.
    yield ROOT / "ToyKit/include/KitCharacter/Behavior/BehaviorData.h"
    yield ROOT / "ToyLib/include/Input/ToolShortcuts.h"
    yield ROOT / "ToyKit/include/KitScene/Audio/SceneAudioDesc.h"
    # Gear Config translates standard group labels and CopyError messages.
    yield ROOT / "ToyKit/include/KitStudio/Asset/StandardAssets.h"
    yield ROOT / "ToyKit/src/KitStudio/Asset/StandardAssets.cpp"
    # Editors pass document errors to Tr(e.what()).
    yield ROOT / "ToyKit/src/KitUI/HUD/HudDocument.cpp"
    yield ROOT / "ToyKit/src/KitUI/HUD/HudJson.cpp"
    yield ROOT / "ToyKit/src/KitUI/HUD/HudLayoutDesc.cpp"
    yield ROOT / "ToyKit/src/KitGameplay/Projectile/ProjectileDocument.cpp"
    # GameplayEffectEditor translates the labels from effect::Definitions().
    yield ROOT / "ToyKit/src/KitGameplay/GameplayEffect.cpp"


def audit(table, files):
    errors = []
    keys = {}
    for line, entry in enumerate(table.read_text(encoding="utf-8").splitlines(), 1):
        if not entry.strip() or entry.lstrip().startswith("//"):
            continue
        match = re.fullmatch(r'\s*\{(' + STRING + r'),\s*(' + STRING + r')\},\s*', entry)
        if not match:
            errors.append(f"{table}:{line}: malformed translation")
            continue
        key, value = map(ast.literal_eval, match.groups())
        if key in keys:
            errors.append(f"{table}:{line}: duplicate {key!r}, first at {keys[key]}")
        keys[key] = line
        if FORMAT.findall(key) != FORMAT.findall(value):
            errors.append(f"{table}:{line}: mismatched format for {key!r}")

    # Named constants and dynamically selected labels count as potential uses.
    literals = set()
    for path in files:
        source = TOKEN.sub(lambda m: m[0] if m[0].startswith('"') else ' ' + '\n' * m[0].count('\n'),
                           path.read_text(encoding="utf-8"))
        for literal in re.findall(STRING, source):
            literals.update(ast.literal_eval(literal).split('\0'))
        for call in CALL.finditer(source):
            text = ''.join(map(ast.literal_eval, re.findall(STRING, call[2])))
            for key in text.split('\0'):
                if key and key not in keys:
                    line = source.count('\n', 0, call.start()) + 1
                    errors.append(f"{path}:{line}: missing {key!r}")
                literals.add(key)
    for key in sorted(keys.keys() - literals):
        errors.append(f"{table}:{keys[key]}: possibly unused {key!r}")
    return errors


if __name__ == "__main__":
    problems = audit(TABLE, sources())
    if problems:
        raise SystemExit('\n'.join(problems))
