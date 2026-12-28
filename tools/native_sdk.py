"""Package just the public native API and the read-only Skyrim 1.5.97 example."""
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


ROOT = Path(__file__).resolve().parents[1]
HEADERS = (
    "Client.h", "ClientSKSE.h", "TintMaskInterface.h",
    "interop/FaceMorphInterface.h", "interop/FixedString.h",
    "interop/IPluginInterface.h", "interop/TintData.h",
)


def build_sdk(directory, version):
    files = {"include/orm/" + h: ROOT / "include/orm" / h for h in HEADERS}
    files.update({p: ROOT / p for p in ("LICENSE", "THIRD_PARTY_NOTICES.md")})
    files["README.md"] = ROOT / "tools/sdk/README.md"
    for name in ("CMakeLists.txt", "Example.cpp"):
        files["example/" + name] = ROOT / "tools/sdk" / name
    archive = directory / f"OpenRaceMenuBackend-{version}-sdk.zip"
    with ZipFile(archive, "w") as out:
        for name, path in sorted(files.items()):
            out.writestr(ZipInfo(name), path.read_bytes(), compress_type=ZIP_DEFLATED)
    with ZipFile(archive) as sdk:
        assert sdk.testzip() is None and sorted(sdk.namelist()) == sorted(files)
        for name, path in files.items():
            assert sdk.read(name) == path.read_bytes(), name
    print(f"Verified native SDK with {len(HEADERS)} headers and SE example source.")
    return archive
