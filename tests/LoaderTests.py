"""Exercise DLL runtime gates without starting Skyrim or invoking a valid Load."""
import ctypes as c
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory


class Query(c.Structure):
    _fields_ = [(name, c.c_uint32) for name in ("skse", "runtime", "editorVersion", "isEditor")]


class Info(c.Structure):
    _fields_ = [("infoVersion", c.c_uint32), ("name", c.c_char_p), ("version", c.c_uint32)]


def pack(major, minor, patch):
    return major << 24 | minor << 16 | patch << 4


def check_filename(plugin):
    # Reproduce the desktop DDNG lookup only after our build is resident.
    kernel = c.WinDLL("kernel32")
    kernel.GetModuleHandleW.argtypes = [c.c_wchar_p]
    kernel.GetModuleHandleW.restype = c.c_void_p
    kernel.LoadLibraryA.argtypes = [c.c_char_p]
    kernel.LoadLibraryA.restype = c.c_void_p
    kernel.FreeLibrary.argtypes = [c.c_void_p]
    kernel.FreeLibrary.restype = c.c_int
    assert kernel.GetModuleHandleW("skee64.dll") == plugin._handle
    probe = kernel.LoadLibraryA(b"skee64.dll")
    assert probe == plugin._handle and kernel.FreeLibrary(probe)
    assert kernel.GetModuleHandleW("skee64.dll") == plugin._handle


def check_vr(plugin, good, load):
    # PluginVersionData layout from pinned CommonLib. Desktop loaders must
    # never select a VR object layout through address-library independence.
    metadata = (c.c_uint32 * (0x350 // 4)).in_dll(plugin, "SKSEPlugin_Version")
    assert list(metadata[0x304//4:0x34c//4]) == [0, 0, good.runtime] + [0]*15
    assert metadata[0x34c//4] == good.skse
    # A genuine version pair with no CSV, a short CSV or a damaged offset
    # must return before CommonLib touches game memory or initializes IDDB.
    previous = Path.cwd()
    with TemporaryDirectory(dir=previous) as tmp:
        try:
            os.chdir(tmp)
            assert not load(good)
            plugins = Path("Data/SKSE/Plugins")
            plugins.mkdir(parents=True)
            csv = plugins / "version-1-4-15-0.csv"
            header = b"id,offset\r\n24900,0.328.0\r\n"
            for content in (header, header.ljust(386219, b"0")):
                csv.write_bytes(content)
                assert not load(good)
        finally:
            os.chdir(previous)


def test(path, name, version, target):
    assert target in ("ON", "OFF", "VR")
    legacy, vr = target == "ON", target == "VR"
    plugin = c.WinDLL(str(Path(path).resolve()))
    filename = Path(path).name.lower() == "skee64.dll"
    if vr:
        assert Path(path).name.lower() not in ("skee64.dll", "skeevr.dll")
    assert bool(getattr(plugin, "ORM_FilenameBridge_v1", None)) == filename
    if filename:
        assert name == "skee"
        check_filename(plugin)
    direct = getattr(plugin, "ORM_GetInterface_v1", None)
    assert bool(direct) == (name == "OpenRaceMenuBackend")
    if direct:
        direct.argtypes = [c.c_char_p, c.c_uint32]
        direct.restype = c.c_void_p
        for service, abi in [(b"BodyMorph", 5), (b"BodyMorph", 6), (b"TintMask", 0), (None, 0)]:
            assert not direct(service, abi), "Provider accessible before SKSE initialization"
    query = getattr(plugin, "SKSEPlugin_Query", None)
    assert bool(query) == (legacy or vr)
    if query:
        query.argtypes = [c.POINTER(Query), c.POINTER(Info)]
        query.restype = c.c_bool
        good = Query(0x020000C0, 0x010400F1) if vr else Query(pack(2, 0, 20), pack(1, 5, 97))
        info = Info()
        assert query(good, info)
        assert (info.infoVersion, info.name, info.version) == (1, name.encode(), pack(*map(int, version.split("."))))
        assert not query(None, info) and not query(good, None)
    load = plugin.SKSEPlugin_Load
    load.argtypes = [c.POINTER(Query)]
    load.restype = c.c_bool
    invalid = [None, Query(pack(2, 0, 20), pack(1, 5, 97), 0, 1),
               Query(pack(2, 3, 1), pack(1, 7, 104), 0, 1), Query(pack(2, 0, 20), pack(1, 5, 80)),
               Query(pack(2, 0, 20), pack(1, 4, 15)), Query(pack(2, 3, 1), pack(1, 8, 0))]
    if vr:
        check_vr(plugin, good, load)
        invalid += [Query(good.skse, good.runtime, 0, 1), Query(good.skse, pack(1, 4, 15)),
                    Query(good.skse, pack(1, 4, 11) | 1), Query(good.skse, good.runtime + 1),
                    Query(pack(2, 0, 11), good.runtime), Query(pack(2, 0, 20), good.runtime),
                    Query(pack(2, 0, 20), pack(1, 5, 97)), Query(pack(2, 2, 3), pack(1, 6, 640)),
                    Query(pack(2, 3, 1), pack(1, 7, 104))]
    elif legacy:
        invalid += [Query(pack(2, 0, 19), pack(1, 5, 97)), Query(pack(2, 2, 3), pack(1, 6, 640)),
                    Query(pack(2, 3, 1), pack(1, 7, 104))]
    else:
        invalid += [Query(pack(2, 0, 20), pack(1, 5, 97)), Query(pack(2, 2, 2), pack(1, 6, 629))]
    if not vr:
        invalid.append(Query(0x020000C0, 0x010400F1))
    for data in invalid:
        if query:
            assert not query(data, Info())
        assert not load(data)
    print(name, "runtime gate passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O")
    test(*sys.argv[1:5])
