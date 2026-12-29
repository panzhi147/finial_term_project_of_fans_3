"""Check physical layer boundaries and forwarding headers without running the game."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
errors = []
cpp = []
for scope in ("battle", "run", "global"):
    for role in ("logic", "interaction", "rendering"):
        layer = ROOT / "src" / scope / role
        sources = [p for p in layer.rglob("*") if p.suffix in (".cpp", ".h", ".hpp")
                   and not {"tests", "battle-tests"}.intersection(p.parts)]
        if not any(p.suffix == ".cpp" for p in sources):
            errors.append(f"{scope}/{role}: no implementation")
        for path in sources:
            text = path.read_text(encoding="utf-8-sig")
            if path.suffix == ".cpp":
                cpp.append(path)
            if role == "logic":
                for inc in re.findall(r'^\s*#include\s*[<"]([^>"]+)', text, re.M):
                    if re.search(r'(^|/)(rendering|interaction|application|Classes|cocos|2d|ui)/|cocos2d\.h', inc):
                        errors.append(f"{path.name}: logic includes {inc}")
            if role == "rendering":
                for op in ("submitGameCommand", "applyChoice", "enterMapNode", "playCardAs",
                           "completeNonCombatRoomAndOpenMap", "finishCombat", "submitChoice"):
                    if re.search(r"\b" + op + r"\s*\(", text):
                        errors.append(f"{path.name}: move {op} to interaction")

for name in ("CombatScene.cpp", "CombatEngine.cpp", "battle_service.cpp", "MapScene.cpp",
             "TitleScene.cpp", "run_session.cpp", "battle_interaction_layer.cpp"):
    if sum(p.name == name for p in cpp) != 1:
        errors.append(f"Expected one implementation of {name}")

# Keep migration shims separate from the canonical source tree.
compat = ROOT / "compat/include"
if not compat.is_dir():
    errors.append("Missing legacy include directory")
for path in compat.rglob("*"):
    if not path.is_file() or "tests" in path.parts:
        continue
    if path.suffix in (".cpp", ".lib"):
        errors.append(f"Duplicate implementation or binary: {path}")
    elif path.suffix in (".h", ".hpp"):
        content = path.read_text(encoding="utf-8-sig")
        includes = re.findall(r'^\s*#include\s*"([^"]+)"', content, re.M)
        if len(includes) != 1 or not (path.parent / includes[0]).is_file():
            errors.append(f"Broken legacy include: {path}")
        elif ROOT / "src" not in (path.parent / includes[0]).resolve().parents:
            errors.append(f"Legacy header must forward directly to src: {path}")
        if re.search(r"^\s*(?:class|struct|enum|namespace)\b", content, re.M):
            errors.append(f"Expected a forwarding header: {path}")

# A broken link in the two entry points hides otherwise compilable code.
for guide in (ROOT / "README.md", ROOT / "src/README.md", ROOT / "docs/README.md"):
    for link in re.findall(r"\]\(([^)\n]+)\)", guide.read_text(encoding="utf-8")):
        target = link.split("#")[0]
        if target and ":" not in target and not (guide.parent / target).exists():
            errors.append(f"Broken source navigation: {guide.name} -> {target}")

consumers = [p.name for p in cpp if "logic" not in p.parts
             for _ in re.finditer(r"(?:\.|->)pollEvents\s*\(", p.read_text(encoding="utf-8-sig"))]
if consumers != ["playback.cpp"]:
    errors.append(f"Unexpected UI event consumers: {consumers}")
if errors:
    sys.exit("\n".join(errors))
print(f"Nine layer directories, {len(cpp)} sources, one UI event consumer, legacy includes OK.")
