"""Check the portable movie contract against registered callbacks in a local skee64 checkout."""
import argparse
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def contract(header):
    rows = re.findall(r'\{"(\w+)", "([nasbo?]*)", Result::(\w+)\}', header)
    assert len(rows) == len({row[0] for row in rows}) == 48, "Unexpected signature set"
    return {name: (args, result) for name, args, result in rows}


def signature(name, body):
    types = {"Number": "n", "String": "s", "Boolean": "b", "Object": "o", "Array": "a"}
    args = {int(i): types[k] for i, k in re.findall(
        r'args\[(\d+)\].GetType\(\) == RE::GFxValue::ValueType::k(\w+)\);', body)}
    if name == "SetItemDyeColor":
        # The reference reads element 3 even for a 3-argument clear.
        assert "args[3].GetNumber()" in body and "kUndefined" in body and "kNull" in body
        args[3] = "?"
    used = set(map(int, re.findall(r'a_params.args\[(\d+)\]', body)))
    assert used == set(range(len(args))), (name, args, used)
    result = "none"
    if "retVal->SetBoolean(" in body:
        result = "error" if name.endswith("Preset") else "success"
    elif "retVal->SetNumber(" in body:
        if "retVal->SetNull()" in body:
            result = "brush"
        elif "g_undoStack." in body and name != "GetActionLimit":
            result = "history"
        else:
            result = "number"
    else:
        for kind in ("Array", "Object", "String"):
            if "Create" + kind + "(a_params.retVal" in body:
                result = kind.lower()
        assert result != "none" or "retVal" not in body, name
    return "".join(args[i] for i in range(len(args))), result


def compare(reference):
    observed = {}
    main = (reference / "main.cpp").read_text(encoding="utf-8-sig")
    bindings = re.findall(r'SKEERegisterScaleformFunction<SKSEScaleform_(\w+)>\(root, view, "(\w+)"\)', main)
    registered = dict(bindings)
    assert len(registered) == len(bindings) == 47
    for file in ["ScaleformCharGenFunctions.cpp", "ScaleformFunctions.cpp"]:
        source = (reference / file).read_text(encoding="utf-8-sig")
        for match in re.finditer(r'void SKSEScaleform_(\w+)::Call\([^\n]*\n?\{(.*?)^\}', source, re.M | re.S):
            if match[1] not in registered:
                continue
            name = registered[match[1]]
            assert name not in observed, name
            observed[name] = signature(name, match[2])
    expected = contract((ROOT / "include/orm/MovieContract.h").read_text(encoding="utf-8"))
    # The editor tools are an extension. Keep the original 47 checks exact.
    assert expected.pop("EditorAction") == ("so", "error")
    mismatches = {k: (observed.get(k), expected.get(k)) for k in observed.keys() | expected.keys()
                  if observed.get(k) != expected.get(k)}
    assert not mismatches, mismatches
    print(f"{len(observed)} registered Scaleform callbacks matched argument and result types.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="skee64 directory of the pinned reference")
    compare(parser.parse_args().reference)
