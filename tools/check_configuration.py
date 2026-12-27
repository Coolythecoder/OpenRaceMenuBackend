"""Compare the documented sections with the parser and an optional pinned skee64 source tree."""
import argparse
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
EXTENSIONS = {("Editor", "bRememberCameraOffsets")}
EXCLUDED = {("Hooks", "bSuppressPatternWarnings")}
TOOLS = ("MaskAdd", "MaskSubtract", "Inflate", "Deflate", "Move", "Smooth")
PROPERTIES = ("Radius", "Strength", "Falloff")
VALUES = ("dbDefault", "dbMin", "dbMax", "dbInterval")
REGIONS = ("Body", "Hands", "Feet", "Face")


def require(ok, text):
    if not ok:
        raise ValueError(text)


def examples():
    names = set()
    section = ""
    for line in (ROOT / "config/OpenRaceMenuBackend.ini").read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("; "):
            continue
        if line.startswith("["):
            require(line.endswith("]"), line)
            section = line[1:-1]
            continue
        match = re.fullmatch(r";(\w+)=(.+)", line)
        require(match and section, f"Active or malformed default setting {line}")
        key = (section, match[1])
        require(key not in names, f"Duplicate example {key}")
        names.add(key)
    return names


def brushes():
    return {(f"Brush/{tool}/{prop}", key) for tool in TOOLS for prop in PROPERTIES for key in VALUES}


def check(reference=None):
    code = (ROOT / "src/Configuration.cpp").read_text(encoding="utf-8")
    parsed = set(re.findall(r'ini\.get\("([^"]+)","(\w+)"', code))
    require({*VALUES, "iNumOverlays", "iSpellOverlays"} ==
            set(re.findall(r'ini\.get\(section,"(\w+)"', code)), "Dynamic keys changed")
    for tool in TOOLS:
        require(f'"{tool}"' in code, tool)
    parsed |= {(f"Overlays/{region}", key) for region in REGIONS for key in ["iNumOverlays", "iSpellOverlays"]}
    parsed |= brushes()
    names = examples()
    require(EXTENSIONS <= names and len(names - EXTENSIONS) == 143 and names == parsed,
            f"Configuration drift {names ^ parsed}")
    if reference:
        original = (reference / "main.cpp").read_text(encoding="utf-8-sig")
        contract = set(re.findall(r'SKEE64GetConfig(?:Option|Value)\("([^"]+)",\s*"([^"]+)"', original))
        require(set(re.findall(r'= "Brush/(\w+)/";', original)) == set(TOOLS), "Upstream brush types changed")
        for value in (*PROPERTIES, *VALUES):
            require(f'= "{value}";' in original, f"Missing original brush constant {value}")
        contract |= brushes()
        expected = (names - EXTENSIONS) | EXCLUDED
        require(contract == expected, f"Reference drift {contract ^ expected}")
        print(f"{len(contract)} pinned reference options. Pattern scanning is absent from this backend.")
    print(f"{len(names)} commented examples match the parser, including {len(brushes())} brush values.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, help="Path to the original skee64 source folder")
    check(parser.parse_args().reference)
