"""Synthetic loose files, load order and TES4 headers. Never touches the game."""
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import zlib
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as XML
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_install import FRONTEND, RUNTIME, MASTERS, check, masters, presentation_only
from fomod import build_installer, desktop_archive, installer_name
import bundle_preview


def plugin(*needs):
    data = b"".join(struct.pack("<4sH", b"MAST", len(s) + 1) + s.encode() + b"\0" for s in needs)
    return struct.pack("<4sI16x", b"TES4", len(data)) + data


def put(path, data=b"x"):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def snapshot(path):
    return {p: hashlib.sha256(p.read_bytes()).digest() for p in path.rglob("*") if p.is_file()}


def exchange_test(root, data):
    logs = root / "logs"
    backend = logs / "OpenRaceMenuBackend.log"
    client = logs / "OBody.log"
    put(data / "SKSE/Plugins/OBody.dll")
    put(data / "OBody.esp", plugin("Skyrim.esm"))
    put(backend, (b"[23:59:59.100] [8] [I] OpenRaceMenuBackend v0-17-0-0\n"
                  b"[23:59:59.990] [9] [I] Provided native interfaces to OBody\n"
                  b"[00:00:03.001] [8] [I] ready\n"))
    when = datetime(2026, 1, 2, 0, 0, 3).timestamp()
    os.utime(backend, (when, when))
    original = (b"[2026-01-01 23:59:58.112] [Global] [info] [8] [main.cpp:1] OBody 5.3.0 is loading...\n"
                b"[2026-01-02 00:00:00.006] [Global] [info] [9] [main.cpp:2] BodyMorph Version 5\n"
                b"[2026-01-02 00:00:00.321] [Global] [info] [1] [Body.cpp:3] Applying preset test\n")
    put(client, original)
    before = snapshot(root)
    report = check(data, logs=logs)
    assert not report.errors and not report.warnings and snapshot(root) == before
    assert any("requires the RaceMenu BodyMorph" in s for s in report.notes)
    assert any("BodyMorph v5" in s and "1 preset" in s for s in report.notes)
    clothed = b"[2026-01-02 00:00:00.522] [Global] [info] [1] [Body.cpp:214] Applied clothed preset to actor Test\n"
    removed = clothed.replace(b"Applied clothed", b"Removing clothed")
    put(client, original + clothed + original + removed + clothed * 3)
    assert any("1 preset request and 3 clothed preset applications" in s
               for s in check(data, logs=logs).notes)
    for old, new in [(b"[9]", b"[8]"), (b"Version 5", b"Version 4"),
                     (b"00.006", b"01.006"), (b"2026", b"2025"), (b" is loading", b" is pending")]:
        put(client, original.replace(old, new))
        assert any("exchange unverified" in w for w in check(data, logs=logs).warnings)
    put(client, original + original.splitlines()[0])
    assert any("exchange unverified" in w for w in check(data, logs=logs).warnings)
    put(root / "test/Scripts/OBodyNative.pex", b"malformed")
    assert any("Could not check OBodyNative" in w for w in check(root / "test").warnings)


def editor_test(root, data):
    logs = root / "menu_logs"
    backend = logs / "OpenRaceMenuBackend.log"
    opening = ["OpenRaceMenuBackend v0-17-0-0", "Bound 28 sculpt functions",
               "Bound 15 CharGen functions to Interface/RaceSex_menu.swf", "Menu RaceSex Menu opening",
               "Published 83 face sliders and 33 tint slots"]
    failed = ["OpenRaceMenu did not accept RSM_Add" + name for name in (
        "Sliders", "Tints", "Warpaints", "BodyTints", "HandTints", "FeetTints", "FaceTints")]

    def logged(messages):
        put(backend, "".join(f"[05:11:12.892] [37300] [I] {msg}\n" for msg in messages).encode())
        before = snapshot(root)
        result = check(data, logs=logs)
        assert snapshot(root) == before
        return result

    for name in FRONTEND:
        if name.endswith(".txt"):
            put(data / name)
    report = logged(opening + failed + ["Menu RaceSex Menu closing"])
    assert any("Missing 11/11" in msg for msg in report.notes)
    assert any("mesheditor.swf" in msg for msg in report.warnings)
    assert any("rejected 7" in msg and "RSM_AddSliders" in msg for msg in report.warnings)
    for name in FRONTEND:
        put(data / name)
    report = logged(opening + failed + ["Menu RaceSex Menu closing", "Menu RaceSex Menu opening"])
    assert not report.warnings and any("registration alone" in msg for msg in report.notes)
    received = "OpenRaceMenu accepted both slider and tint updates"
    rejected = ["OpenRaceMenuBackend v1-2-1-0 (Skyrim 1.5.97)", "SKEE co-save: 0 imported of 52612 records",
                "Last SKEE record 4F565256 v2", "Rejected SKEE co-save: Truncated SKEE record"]
    report = logged(rejected + opening[1:] + [received])
    assert any("4F565256 v2" in w and "original save pair" in w for w in report.warnings)
    assert not logged(rejected + opening + [received]).warnings
    report = logged(opening + failed + [received, "Sculpt editor opened with 7 parts, 7 morphable"])
    assert not report.warnings and any("entered Sculpt" in msg for msg in report.notes)
    assert any("accepted slider" in msg for msg in report.notes)
    comparison = ("Editor entry compared gameplay face: morphs true, presets false, weight false, "
                  "head parts 2, face texture false, hair palette true, tints 1, skipped slots 0")
    applied = "Editor entry restored changed gameplay face fields"
    carried = ("Face layer 00000014 on part 0005150F: editor entry true, replaced true, "
               "inherited 612 vertices, updated false")
    report = logged(opening + [comparison, applied, carried, carried.replace("00000014", "00000015"),
                               carried.replace("entry true", "entry false")])
    assert any("0.17.0" in msg for msg in report.notes)
    assert any("morphs, head parts 2, hair palette, tints 1" in msg for msg in report.notes)
    assert any("restoring changed" in msg for msg in report.notes)
    assert any("carried over 612" in msg for msg in report.notes)
    assert not any("preview tints" in msg for msg in report.notes)
    live_preview = comparison.replace("skipped slots 0", "preview tints 4, skipped slots 2")
    report = logged(opening + [live_preview, applied, carried])
    assert any("tints 1, preview tints 4. Skipped tint slots 2." in msg for msg in report.notes)
    waiting = "Editor entry waiting for selected face geometry"
    late = "Editor entry face geometry available on check 4"
    timeout = "Editor entry selected face geometry still unavailable after eight checks"
    report = logged(opening + [waiting, late])
    assert not report.warnings and any("available on check 4" in msg for msg in report.notes)
    report = logged(opening + [waiting, late.replace("4", "9")])
    assert any("No later result" in msg for msg in report.notes) and not report.warnings
    report = logged(opening + [waiting, timeout, late])
    assert any("geometry check failed" in msg for msg in report.warnings)
    report = logged(opening + [waiting, "Menu RaceSex Menu closing", "Menu RaceSex Menu opening", timeout])
    assert not report.warnings and not any("waited for face" in msg for msg in report.notes)
    queued = "Player face load queued: 612 sculpt offsets, 0 custom sliders"
    matched = ("Player face load check 2: ready, matched 612 of 612 sculpt offsets, 1 active parts, "
               "1 changed, 1 model refreshes, 0 inherited vertices")
    waiting_part = matched.replace("ready, matched 612", "waiting for compatible head parts, matched 0")
    timedout = "Player face load incomplete. Waiting for a camera or cell transition"
    face_log = ["OpenRaceMenuBackend v0-17-2-0", queued]
    report = logged(face_log)
    assert any("No player face check" in msg for msg in report.notes)
    report = logged(face_log + [waiting_part, timedout])
    assert any("ended without a complete match" in msg for msg in report.warnings)
    report = logged(face_log + [waiting_part, timedout, matched])
    assert not report.warnings and any("matched 612 of 612" in msg for msg in report.notes)
    report = logged(face_log + [matched, "New game: waiting for the player's attached cell and 3D"])
    assert not any("matched 612" in msg for msg in report.notes)
    close = "Player face check 2 on main thread at loading menu close"
    dynamic = ("Player face mesh check 2: 612 of 612 edited vertices match, 0 neutral, 0 other, "
               "0 unavailable parts, 0 failed, 1 repairs, alternate head true")
    report = logged(face_log + [close, matched, dynamic])
    assert not report.warnings and any("loading menu closed" in msg for msg in report.notes)
    assert any("Requested 1 reset repairs" in msg for msg in report.notes)
    assert any("exact dynamic mesh match" in msg for msg in report.notes)
    assert any("attached head" in msg for msg in report.notes)
    missed = dynamic.replace("612 of", "0 of").replace("0 neutral", "612 neutral").replace("0 failed", "1 failed")
    report = logged(face_log + [matched, missed])
    assert any("1 failed checks" in msg for msg in report.warnings)
    report = logged(face_log + [matched, missed, matched, dynamic])
    assert not report.warnings and any("Requested 2 reset repairs" in msg for msg in report.notes)
    report = logged(face_log + [matched, dynamic.replace("612 of", "610 of").replace("0 other", "2 other")])
    assert any("Animations" in msg for msg in report.notes)
    assert not any("exact dynamic mesh match" in msg for msg in report.notes)
    for invalid in (dynamic.replace("check 2", "check 3"), dynamic.replace("612 of", "613 of")):
        report = logged(face_log + [matched, invalid])
        assert any("No matching third-person" in msg for msg in report.notes)
    report = logged(face_log + [matched, dynamic, queued])
    assert not any("dynamic mesh" in msg for msg in report.notes)
    report = logged(face_log + [matched, dynamic, matched])
    assert any("No matching third-person" in msg for msg in report.notes)
    def timed(items):
        put(backend, "".join(f"[{stamp}] [36248] [I] {msg}\n" for stamp, msg in items).encode())
        before = snapshot(root)
        result = check(data, logs=logs)
        assert before == snapshot(root)
        return " ".join(result.notes)

    clock = [("08:51:39.246", face_log[0]), ("08:55:35.176", queued),
             ("08:55:35.455", "Menu Loading Menu closing")]
    cap = "Game thread wake limit reached. Waiting for an external frame"
    delayed = clock + [("08:55:44.969", cap)] * 6 + [("08:56:07.701", matched),
                                                   ("08:56:10.097", matched.replace("check 2", "check 4"))]
    resumed = "Game thread resumed with 154 queued scene tasks. Executed 4 this pass"
    for route in ("", " via input frame", " via SKSE"):
        text = timed(delayed + [("08:56:08.058", resumed + route)])
        assert f"Game thread resumed{route} with 154 queued jobs" in text and "pass ran 4" in text
        assert "queued jobs" not in timed(delayed + [("08:56:08.058", resumed + route), ("08:56:09.000", queued)])
    for route in ("input frame", "overdue input frame", "SKSE"):
        detail = f" via {route}. Wake wait 3241 ms, execution 107 ms, worker rejections 5"
        summary = timed(delayed + [("08:56:08.058", resumed + detail)])
        assert "waited 3241 ms and ran for 107 ms" in summary and "totaled 5" in summary
        assert f"via {route} with 154" in summary
        assert "queued jobs" not in timed(delayed + [("08:56:08.058", resumed + detail + "0X")])
        assert "queued jobs" not in timed(delayed + [("08:56:08.058", resumed.replace("154", "2") + detail)])
    assert "queued jobs" not in timed(delayed + [("08:56:08.058", resumed + " via unknown")])
    assert "queued jobs" not in timed(delayed + [("08:56:08.058", resumed.replace("Executed 4", "Executed 200"))])
    notes = timed(delayed)
    assert "32.246 s after loading closed" in notes and "6 worker wake limits" in notes
    later = timed(delayed + [("09:00:01.002", queued)])
    assert "32.246" not in later and "wake limit" not in later
    crossed = [("23:59:30.000", face_log[0]), ("23:59:59.700", queued),
               ("23:59:59.875", "Menu Loading Menu closing"), ("23:59:59.910", waiting_part),
               ("00:00:00.000", matched), ("00:00:00.001", dynamic)]
    notes = timed(crossed)
    assert "0.035 s after loading closed" in notes and "0.125 s after loading closed" in notes
    assert "0.126 s after loading closed" in notes
    notes = timed(clock + [("08:55:34.999", matched)])
    assert "after loading closed" not in notes
    notes = timed(clock + [("nonsense", matched)])
    assert "after loading closed" not in notes
    notes = timed(clock + [("28:61:99.999", matched)])
    assert "after loading closed" not in notes
    # A later cell transition cannot supply a timestamp for a missing first close.
    notes = timed(clock[:2] + [("08:55:36.000", "Menu Loading Menu opening"),
                              ("08:55:37.000", "Menu Loading Menu closing"), ("08:55:38.000", matched)])
    assert "after loading closed" not in notes
    assert "after loading closed" not in timed(delayed + [("09:01:00.000", face_log[0])])
    stale = root / "OpenRaceMenuBackend-0.17.1.zip"
    with ZipFile(stale, "w") as output:
        for name in RUNTIME:
            output.writestr(name, b"x")
    with ZipFile(stale) as package:
        report = check(data, package=package, logs=logs)
        assert any("log cannot verify runtime behavior of the supplied 0.17.1" in msg for msg in report.notes)
    unavailable = "Editor entry has no eligible gameplay snapshot for this session"
    report = logged(opening + [comparison, applied, carried, "Menu RaceSex Menu closing"] + opening[3:] +
                    [unavailable, "Menu RaceSex Menu closing", comparison])
    assert not any("Gameplay comparison" in msg or "restoring changed" in msg or "carried over" in msg
                   for msg in report.notes)
    assert any("No eligible" in msg for msg in report.notes) and not report.warnings
    report = logged(opening + ["Editor entry check failed: missing palette"])
    assert any("check failed" in msg for msg in report.warnings)
    entry = "Sculpt editor opened with 7 parts, 5 morphable"
    release = ("Sculpt editor released with 3 geometry actions, 1 mask actions, 2 mirrored geometry actions, "
               "2 backward steps, 1 forward steps, 0 rejected publishes")
    existing = "Sculpt editor began with 612 existing vertex offsets"
    report = logged(opening + [entry, existing, release])
    assert any("began with 612" in msg for msg in report.notes)
    report = logged(opening + [entry, existing, release, entry])
    assert not any("began with" in msg for msg in report.notes)
    report = logged(opening + [entry, existing, release, entry, existing.replace("612", "0"), release])
    assert any("began with 0" in msg for msg in report.notes)
    report = logged(opening + [entry, release] * 3 + ["Menu RaceSex Menu closing", entry, release] + failed)
    assert not report.warnings and any("entered Sculpt 3" in msg for msg in report.notes)
    assert any("3 native Sculpt releases" in msg and "actions 9" in msg and
               "backward steps 6" in msg and "forward steps 3" in msg for msg in report.notes)
    assert any("closure" in msg for msg in report.notes)
    report = logged(opening + [entry, release, "Menu RaceSex Menu closing"] +
                    opening[3:] + ["Could not create the sculpt editor for 00000014"])
    assert any("1 failed Sculpt" in msg for msg in report.warnings)
    assert not any("native Sculpt releases" in msg or "entered Sculpt" in msg for msg in report.notes)
    report = logged(opening + [entry, release.replace("0 rejected", "2 rejected")])
    assert any("rejected 2 Sculpt updates" in msg for msg in report.warnings)
    report = logged(opening + failed + ["OpenRaceMenuBackend v1-0-0-0"])
    assert not report.warnings and any("No character editor" in msg for msg in report.notes)
    loaded = ("Loaded 308 keyed body values and 1 appearance records, 0 empty names, "
              "0 pending attachments, 0 equipment transforms to rebuild")
    paint = "Player paint load queued: 2 textured slots"
    initial = ("Player paint check 1 at loading menu close: 2 saved, third person 2/2 matched (2 with skin), "
               "first person 1/2 matched (1 with skin), deferred false, updated true")
    later = ("Player paint check 12 at game task: 2 saved, third person 0/0 matched (0 with skin), "
             "first person 0/0 matched (0 with skin), deferred true, updated false")
    paint_log = [opening[0], loaded, paint]
    report = logged(paint_log + [initial])
    assert not report.warnings and any("paint check 1 at loading menu close" in msg and
                                       "Third person matched 2/2 (2 with skin)" in msg and
                                       "first person matched 1/2 (1 with skin)" in msg and
                                       "Deferred false, updated true" in msg for msg in report.notes)
    report = logged(paint_log + [initial, queued, later, matched])
    assert any("paint check 12 at game task" in msg and "Deferred true, updated false" in msg for msg in report.notes)
    assert not any("paint check 1 at" in msg for msg in report.notes)
    assert any("matched 612 of 612" in msg for msg in report.notes)
    for suffix in ([], [initial, paint], [initial.replace("1/2", "2/2")], [initial.replace("2/2", "2/1")]):
        report = logged(paint_log + suffix)
        assert any("queued for 2 textured slots" in msg and "No player paint check" in msg for msg in report.notes)
    for reset in (loaded, "New game: waiting for the player's attached cell and 3D", opening[0]):
        report = logged(paint_log + [initial, reset, later])
        assert not any("paint" in msg.lower() for msg in report.notes)
    view = " editor camera offsets x=12.5 y=-6 z=8.1"
    close = "Menu RaceSex Menu closing"
    report = logged(opening + ["Changed" + view, close, "Saved" + view])
    assert any("Changed editor offsets" in msg and "Height 8.1" in msg for msg in report.notes)
    assert any("Saved editor offsets" in msg and "Horizontal 12.5" in msg for msg in report.notes)
    report = logged(opening + ["Changed" + view, close, "Saved" + view, loaded, "Loaded" + view] +
                    opening[3:] + ["Restored" + view, close])
    assert any("Restored editor offsets" in msg and "Distance -6" in msg for msg in report.notes)
    assert any("Loaded editor offsets" in msg for msg in report.notes)
    assert not any("Saved editor offsets" in msg or "Changed editor offsets" in msg for msg in report.notes)
    report = logged(opening + ["Changed" + view, "Editor camera offsets cleared", close])
    assert any("offsets were cleared" in msg for msg in report.notes)
    assert not any("Changed editor offsets" in msg for msg in report.notes)
    report = logged(opening + ["Restored" + view, loaded, "Loaded" + view.replace("8.1", "1e301"),
                              "Saved" + view.replace("12.5", "nan"), "Changed" + view])
    assert not any("editor offsets" in msg for msg in report.notes)
    report = logged(opening + ["Camera panel rejected editor offsets", close])
    assert any("camera" in msg.lower() for msg in report.warnings)
    held = "SKSE task on a loading worker. Holding scene changes for the game thread"
    report = logged(opening + [loaded, held.replace("a loading worker", "a worker")])
    assert any("deferred scene" in msg for msg in report.notes)
    report = logged(opening + [received, entry, release, loaded, held])
    assert not report.warnings and any("308 body values" in msg for msg in report.notes)
    assert any("deferred scene" in msg for msg in report.notes)
    assert any("No character editor" in msg for msg in report.notes)
    assert not any("entered Sculpt" in msg or "accepted slider" in msg for msg in report.notes)
    report = logged(opening + [loaded, held, "Retrying deferred game task after a UI callback",
                              "Game thread resumed with 87 queued scene tasks. Executed 21 this pass",
                              "Restored actor updates submitted"] + opening[3:] + [received])
    assert not any("deferred scene" in msg for msg in report.notes)
    assert any("submitted restored" in msg for msg in report.notes)
    assert any("one more game-thread wake" in msg for msg in report.notes)
    assert any("accepted slider" in msg for msg in report.notes)
    report = logged(opening + [loaded, held, "Retrying deferred game task after a UI callback",
                              "OpenRaceMenuBackend v1-0-0-0"])
    assert not any("one more game-thread wake" in msg or "308 body values" in msg for msg in report.notes)
    report = logged(opening + [loaded, held, "New game: waiting for the player's attached cell and 3D"])
    assert not any("deferred scene" in msg or "308 body values" in msg for msg in report.notes)
    put(data / "Interface/openrm/mesheditor.swf", b"")
    report = logged(opening)
    assert any("Missing 1/11" in msg for msg in report.notes)
    put(data / "Interface/openrm/mesheditor.swf")


def reskin_test(root):
    from unittest.mock import patch

    def tag(code, data=b""):
        if len(data) < 63:
            return struct.pack("<H", code << 6 | len(data)) + data
        return struct.pack("<HI", code << 6 | 63, len(data)) + data

    def movie(tags, compressed=False):
        body = b"\x08\0" + struct.pack("<HH", 24 << 8, 1) + tags + tag(1) + tag(0)
        return ((b"CWS" if compressed else b"FWS") + struct.pack("<BI", 10, len(body) + 8)
                + (zlib.compress(body) if compressed else body))

    # One frame with an RGB shape, an RGBA gradient, a bitmap and a nested sprite.
    blue = b"\x10\x20\xff"
    red = b"\xff\x20\x10"
    rect = b"\x08\0"
    shape = b"\x01\0" + rect + b"\x01\0" + blue + b"\0\x10\0"
    gradient = (b"\x02\0" + rect + b"\x01\x10\0\x02\0" + blue + b"\xff\xff" +
                red + b"\xff\0\x10\0")
    bitmap = struct.pack("<HBHH", 3, 5, 2, 1)
    pixels = b"\xff" + blue + b"\xff" + red
    sprite = struct.pack("<HH", 4, 1) + tag(12, b"\x06\0") + tag(1) + tag(0)
    placed = tag(26, b"\x02\x01\0\x01\0")
    action = tag(12, b"\x06" * 65 + b"\0")
    common = tag(9, blue) + tag(2, shape) + tag(32, gradient)
    tail = tag(39, sprite) + placed + action
    image = tag(36, bitmap + zlib.compress(pixels))
    source = movie(common + image + tail, True)
    changed = movie(common.replace(blue, red) + tag(36, bitmap + zlib.compress(pixels[::-1])) + tail)
    assert presentation_only(source, changed)
    assert presentation_only(source, movie(common + image + tail))
    assert presentation_only(source, movie(common.replace(blue, red) + image + tail, True))
    for other in (
            b"bad", b"ZWS" + source[3:], source + b"trailer", source[:-1], source[:9] + b"broken",
            source[:4] + struct.pack("<I", 64 << 20) + source[8:],
            source[:4] + struct.pack("<I", 12) + source[8:], changed[:12] + b"\x02" + changed[13:],
            movie(common + image + tail + tag(1)), movie(common + image + placed + action),
            movie(common + image + tail.replace(placed, tag(26, b"\x02\x02\0\x01\0"))),
            movie(common + image + tail.replace(action, tag(12, b"\x07" * 65 + b"\0"))),
            movie(common + image + tail.replace(sprite, sprite.replace(b"\x06", b"\x07"))),
            movie(common.replace(shape, shape[:-1] + b"\x01") + image + tail),
            movie(common.replace(shape, b"\x02" + shape[1:]) + image + tail),
            movie(common.replace(gradient, gradient.replace(b"\x02\0" + blue, b"\x02\x80" + blue)) + image + tail),
            movie(common + tag(36, bitmap + zlib.compress(pixels * 10)) + tail),
            movie(common + tag(36, bitmap + b"invalid") + tail),
            movie(common + tag(36, bitmap + zlib.compress(pixels) + b"trailing") + tail),
            movie(common + tag(36, bitmap + zlib.compress(pixels)) + tail[:-1]),
            movie(struct.pack("<HI", 2 << 6 | 63, 0xffffffff))):
        assert not presentation_only(source, other)

    data = root / "Data"
    reference = root / "ui.zip"
    for name in RUNTIME:
        put(data / name)
    with ZipFile(reference, "w") as archive:
        for name in FRONTEND:
            contents = source if name.endswith(".swf") else b"test"
            archive.writestr(name, contents)
            put(data / name, contents)
    put(data / FRONTEND[0], changed)
    put(data / "Interface/openrm/skin.ini", b"[Colors]\n")
    with ZipFile(reference) as archive:
        assert check(data, frontend=archive).errors  # Unknown reference never permits a reskin.
        trusted = hashlib.sha256(hashlib.sha256(source).digest() * 10).hexdigest()
        with patch("check_install.MOVIES_101", trusted):
            before = snapshot(root)
            result = check(data, frontend=archive)
            assert not result.errors and result.matched == 20 and snapshot(root) == before
            assert any("reskin" in w for w in result.warnings)
            assert any("skin.ini" in note for note in result.notes)
            put(data / FRONTEND[0], movie(common + image + tail.replace(action, b"")))
            assert check(data, frontend=archive).errors


def frontend_test(root, data):
    from unittest.mock import patch

    assert len(FRONTEND) == 21 and sum(p.endswith(".swf") for p in FRONTEND) == 10
    file = root / "frontend.zip"
    with ZipFile(file, "w") as ui:
        for name in FRONTEND:
            put(data / name)
            ui.writestr(name.lower(), b"x")
        ui.writestr("SKSE/Plugins/OpenRaceMenu.dll", b"do not use upstream DLL")
        ui.writestr("../Interface/racesex_menu.swf", b"ignore")
    before = snapshot(root)
    with ZipFile(file) as ui:
        report = check(data, frontend=ui)
        assert not report.errors and report.matched == 21 and snapshot(root) == before
        assert any("Reference SWFs differ" in w for w in report.warnings)
        partial = root / "editor-only"
        for name in FRONTEND:
            if not name.endswith(".txt"):
                put(partial / name)
        sample = hashlib.sha256(hashlib.sha256(b"x").digest() * 10).hexdigest()
        with patch("check_install.MOVIES_101", sample):
            report = check(partial, frontend=ui)
            assert any("All 11 editor resources" in s and "0/10" in s for s in report.notes)
            assert sum("Missing loose frontend file" in s for s in report.errors) == 10
            put(partial / FRONTEND[0], b"y")
            assert not any("All 11 editor resources" in s for s in check(partial, frontend=ui).notes)
        put(data / FRONTEND[0], b"y")
        put(data / FRONTEND[1], b"z")
        put(data / FRONTEND[2], b"")
        report = check(data, frontend=ui)
        assert report.matched == 18 and len(report.errors) == 2
        assert any("openrm.ini" in w for w in report.warnings)
    with ZipFile(file, "a") as ui:
        ui.writestr(FRONTEND[0].upper(), b"y")
    with ZipFile(file) as ui:
        assert any("Duplicate" in err for err in check(data, frontend=ui).errors)
    with ZipFile(file, "w") as ui:
        ui.writestr(FRONTEND[0], b"y")
    with ZipFile(file) as ui:
        assert any("ZIP lacks" in err for err in check(data, frontend=ui).errors)


def fomod_inputs(root, version):
    data = root / "Data"
    base = "OpenRaceMenuBackend-" + version
    standalone = root / (base + "-se-1.5.97.zip")
    for path, dll in ((standalone, b"se"), (root / (base + ".zip"), b"ae")):
        with ZipFile(path, "w") as output:
            for name in RUNTIME:
                output.writestr(name, dll if name.endswith(".dll") else b"x")
                if not name.endswith(".dll"):
                    put(data / name)
    with ZipFile(root / (base + "-masters.zip"), "w") as output:
        for name in MASTERS:
            output.writestr(name, plugin("Skyrim.esm"))
            output.writestr("SEQ/" + Path(name).stem + ".seq", b"x")
    compatibility = {"Modern": b"ae-compat", "Legacy": b"se-compat"}
    return standalone, compatibility


def fomod_test(root):
    data = root / "Data"
    version = "1.1.0"
    archive = root / installer_name(version)
    assert archive.name == "OpenRaceMenuBackend-1.1-fomod.zip"
    assert installer_name("1.1.1") == "OpenRaceMenuBackend-1.1.1-fomod.zip"
    logs = root / "logs"
    put(logs / "OpenRaceMenuBackend.log",
        b"[22:20:52.853] [55280] [I] OpenRaceMenuBackend v1-0-2-0 (Skyrim 1.5.97)\n")
    for name in FRONTEND:
        put(data / name)
    standalone, compatibility = fomod_inputs(root, version)
    archive.write_bytes(desktop_archive(root, version, compatibility).getbuffer())
    # Test the combined installer too. Vortex transcodes the script string
    # before validation, so parsing the original ZIP bytes alone is insufficient.
    with ZipFile(archive) as package:
        files = {name: package.read(name) for name in (bundle_preview.CONFIG, bundle_preview.INFO)}
    bundle_preview.configure(files)
    assert XML.fromstring(files[bundle_preview.INFO]).findtext("Name") == bundle_preview.TITLE
    assert XML.fromstring(files[bundle_preview.CONFIG]).findtext("moduleName") == bundle_preview.TITLE
    assert bundle_preview.INSTALLER == f"Open-Source-RaceMenu-{bundle_preview.DISPLAY_VERSION}.zip"
    for name, tag in ((bundle_preview.CONFIG, "config"), (bundle_preview.INFO, "fomod")):
        raw = files[name]
        assert raw.startswith(b"<" + tag.encode()), f"{name} must start at the root element"
        converted = b"\xfe\xff" + raw.decode("utf-8").encode("utf-16-be")
        assert XML.fromstring(converted).tag == tag
    assert len(XML.fromstring(files[bundle_preview.CONFIG]).findall("installSteps/installStep")) == 2
    with ZipFile(archive, "a") as output:
        output.writestr("Common/../../outside", b"ignored")
    with ZipFile(archive) as package:
        for folder, content, runtime in (("Modern", b"ae", "1.6.640"), ("Legacy", b"se", "1.5.97")):
            for name in RUNTIME[:3]:
                put(data / name, content)
            before = snapshot(root)
            result = check(data, package=package, logs=logs)
            assert not result.errors and result.matched == len(RUNTIME)
            assert any("FOMOD selection for Skyrim " + runtime in note for note in result.notes)
            assert any("cannot verify runtime behavior of the supplied 1.1.0" in note for note in result.notes)
            assert snapshot(root) == before
            put(data / "SKSE/Plugins/OpenRaceMenuNative.dll", compatibility[folder])
            assert check(data, package=package).errors
            put(data / "SKSE/Plugins/OpenRaceMenuNative.dll", content)

            # Build the alternate install without ever placing a second
            # bridge in the standard fixture. The runtime name alone is
            # insufficient to distinguish the compatibility binary.
            alternate = root / folder / "Data"
            for name in FRONTEND + RUNTIME:
                if name != "SKSE/Plugins/OpenRaceMenuNative.dll":
                    put(alternate / name, content if name.endswith(".dll") else b"x")
            bridge = alternate / "SKSE/Plugins/skee64.dll"
            put(bridge, compatibility[folder])
            before = snapshot(root)
            result = check(alternate, package=package)
            assert not result.errors and result.matched == len(RUNTIME)
            assert any("FOMOD selection for Skyrim " + runtime in note for note in result.notes)
            assert any("Verified skee64.dll" in note for note in result.notes)
            assert any("Unverified skee64.dll" in err for err in check(alternate).errors)
            with ZipFile(standalone) as reference:
                assert any("Unverified skee64.dll" in err for err in check(alternate, package=reference).errors)
            assert snapshot(root) == before
            for name in MASTERS:
                put(alternate / name, plugin("Skyrim.esm"))
                put(alternate / "SEQ" / (Path(name).stem + ".seq"))
            result = check(alternate, package=package)
            assert not result.errors and result.matched == len(RUNTIME) + 4
            other = "Legacy" if folder == "Modern" else "Modern"
            for invalid in (b"", b"unknown", content, compatibility[other]):
                put(bridge, invalid)
                result = check(alternate, package=package)
                assert any("skee64.dll" in err for err in result.errors)
                assert not any("Verified skee64.dll" in note for note in result.notes)
            put(bridge, compatibility[folder])
            put(alternate / RUNTIME[0], b"se" if folder == "Modern" else b"ae")
            assert any("exactly one matching" in err for err in check(alternate, package=package).errors)
            put(alternate / RUNTIME[0], content)
            put(alternate / "SKSE/Plugins/OpenRaceMenuNative.dll", content)
            assert any("Both OpenRaceMenuNative.dll and skee64.dll" in err
                       for err in check(alternate, package=package).errors)
        put(data / MASTERS[0], plugin("Skyrim.esm"))
        put(data / "SEQ/RaceMenu.seq")
        assert check(data, package=package).matched == len(RUNTIME) + 2
        put(data / "SEQ/RaceMenu.seq", b"changed")
        assert any("RaceMenu.seq" in msg for msg in check(data, package=package).errors)
        put(data / RUNTIME[0], b"ae")
        assert any("exactly one matching" in msg for msg in check(data, package=package).errors)
        put(data / RUNTIME[0], b"se")
        put(data / "SEQ/RaceMenu.seq")
    with ZipFile(standalone) as package:
        result = check(data, package=package, logs=logs)
        assert not result.errors and result.matched == len(RUNTIME)
        assert any("cannot verify runtime behavior of the supplied 1.1.0" in note for note in result.notes)
    with ZipFile(standalone, "a") as output:
        output.writestr("Scripts/Extra.pex", b"unexpected")
    try:
        build_installer(root, version, compatibility)
    except ValueError as error:
        assert "differ only" in str(error)
    else:
        raise AssertionError("Incompatible shared payloads must stop the installer build")


def preview_companion_test(root):
    data = root / "Data"
    companion = "SKSE/Plugins/OpenRaceMenu.dll"
    marker = b"MZ\0SKEE could not load this preset\0"
    for name in RUNTIME + FRONTEND:
        put(data / name)
    put(data / companion, marker)

    def hints(result):
        return [msg for msg in result.errors if "SKEE could not load this preset" in msg]

    assert not hints(check(data))
    for fomod in (False, True):
        archive = root / "reference.zip"
        with ZipFile(archive, "w") as out:
            if fomod:
                out.writestr("fomod/ModuleConfig.xml", b"<config/>")
            for name in RUNTIME:
                prefix = ("Modern/" if name.endswith(".dll") else "Common/") if fomod else ""
                out.writestr(prefix + name, b"x" * len(marker) if name == companion else b"x")
        with ZipFile(archive) as package:
            result = check(data, package=package)
            assert any(("exactly one matching" if fomod else "Installed file differs") in err
                       for err in result.errors)
            advice = hints(result)
            assert len(advice) == 1 and companion in advice[0] and "bundled" in advice[0]
            for other in (b"MZ unrelated", marker + b"ORM_GetPreviewAPI"):
                put(data / companion, other)
                assert not hints(check(data, package=package))
            put(data / companion, marker)
            with (data / companion).open("ab") as stream:
                stream.truncate(64 * 1024 * 1024)
            assert not hints(check(data, package=package))
            put(data / companion, marker)
    # A different DLL can fail even when this exact companion is in the ZIP.
    with ZipFile(archive, "a") as out:
        out.writestr("Legacy/" + companion, marker)
    with ZipFile(archive) as package:
        result = check(data, package=package)
        assert result.errors and not hints(result)


def bundled_test(root):
    data = root / "Data"
    archive = root / bundle_preview.INSTALLER
    logs = root / "logs"
    version = bundle_preview.VERSION
    put(logs / "OpenRaceMenuBackend.log",
        (f"[22:20:52.853] [55280] [I] OpenRaceMenuBackend v{version.replace('.', '-')}-0 "
         "(Skyrim VR 1.4.15, SKSEVR 2.0.12, VR Address Library 0.328.0)\n").encode())
    with ZipFile(archive, "w") as output:
        output.writestr("fomod/ModuleConfig.xml", b"<config/>")
        for name in RUNTIME + FRONTEND:
            put(data / name)
            output.writestr(("VR/" if name.endswith(".dll") else "Common/") + name, b"x")
    with ZipFile(archive) as package:
        result = check(data, package=package, logs=logs)
        assert not result.errors and result.matched == len(RUNTIME) + len(FRONTEND)
        assert any("FOMOD selection for Skyrim VR 1.4.15" in n for n in result.notes)
        assert any(f"version {version}" in n for n in result.notes)
        assert not any("cannot verify runtime behavior" in n for n in result.notes)
        put(logs / "OpenRaceMenuBackend.log", b"[22:20:52.853] [55280] [I] OpenRaceMenuBackend v0-9-0-0\n")
        stale = check(data, package=package, logs=logs)
        assert any(f"cannot verify runtime behavior of the supplied {version}" in n for n in stale.notes)
        put(data / FRONTEND[0], b"unrelated menu")
        assert any(FRONTEND[0] in e for e in check(data, package=package).errors)
        put(data / FRONTEND[0])
        put(data / "SKSE/Plugins/skeevr.dll", b"conflicting bridge")
        assert any("skeevr.dll" in e for e in check(data, package=package).errors)


def main():
    with TemporaryDirectory() as temp:
        root = Path(temp)
        fomod_test(root / "installer")
        preview_companion_test(root / "preview")
        bundled_test(root / "bundled")
        data = root / "Data"
        missing = check(data)
        assert missing.errors
        for name in RUNTIME:
            put(data / name)
        editor_test(root, data)
        exchange_test(root, data)
        frontend_test(root, data)
        reskin_test(root / "reskin")
        for name in FRONTEND:
            put(data / name)
        put(data / "Test.esp", plugin("Skyrim.esm", "RACEmenu.ESP"))
        put(data / "Optional.esp", plugin("RaceMenuPlugin.esp"))
        put(data / "RaceMenu.esp", plugin("Skyrim.esm"))
        put(data / "SEQ/RaceMenu.seq")
        assert masters(data / "Test.esp") == ["skyrim.esm", "racemenu.esp"]
        profile = root / "plugins.txt"
        put(profile, b"\xef\xbb\xbf# sample\r\n*RaceMenu.esp\r\n*TEST.esp\r\nOptional.esp\r\n")
        z = root / "build.zip"
        with ZipFile(z, "w") as package:
            for rel in RUNTIME + (MASTERS[0], "SEQ/RaceMenu.seq"):
                package.write(data / rel, rel)
        before = snapshot(root)
        with ZipFile(z) as package:
            report = check(data, profile, package, package)
            assert not report.errors and not report.warnings and report.matched == len(RUNTIME) + 2
            assert any("Test.esp requires RaceMenu.esp" in note for note in report.notes)
            assert snapshot(root) == before
            put(data / RUNTIME[-1], b"y")
            assert any("differs" in err for err in check(data, profile, package).errors)
        put(profile, b"*TEST.esp\r\nRaceMenu.esp\r\n")
        assert any("lacks" in err for err in check(data, profile).errors)
        put(profile, b"*TEST.esp\r\n*RaceMenu.esp\r\n")
        assert any("before" in err for err in check(data, profile).errors)
        put(data / "RaceMenu.bsa")
        put(data / "SKSE/Plugins/skee64.dll")
        put(data / "Test.esp", plugin("Bad.esp")[:-2])
        report = check(data, profile)
        assert any("skee64" in msg for msg in report.errors)
        assert any("RaceMenu.bsa" in msg for msg in report.warnings)
        assert any("incomplete" in msg for msg in report.warnings)
        archive = data / "RaceMenu.bsa"
        stage = root / "Staging"
        staged = stage / "Faster Archives - Repacked" / archive.name
        staged.parent.mkdir(parents=True)
        os.link(archive, staged)
        manifest = data / "vortex.deployment.json"
        record = {"gameId": "skyrimse", "targetPath": str(data), "stagingPath": str(stage),
                  "files": [{"relPath": "racemenu.bsa", "source": staged.parent.name, "target": ""}]}
        put(manifest, json.dumps(record).encode())
        before = snapshot(root)
        report = check(data, profile)
        assert snapshot(root) == before
        assert any(str(archive) in msg and "separate evidence" in msg for msg in report.notes)
        assert any(str(staged) in msg and "Same file" in msg for msg in report.notes)
        assert any("Visible compatibility" in msg for msg in check(data).notes)
        put(profile, b"*TEST.esp\nRaceMenu.esp\n")
        report = check(data, profile)
        assert not any("RaceMenu.bsa" in msg for msg in report.warnings)
        assert any("Same file" in msg for msg in report.notes)
        record["files"][0]["source"] = "Removed mod"
        put(manifest, json.dumps(record).encode())
        assert any("unconfirmed" in msg for msg in check(data, profile).notes)
        record["targetPath"] = str(root / "Old Data")
        put(manifest, json.dumps(record).encode())
        assert any("another Data" in msg for msg in check(data, profile).notes)
        put(manifest, b"{")
        assert any("could not be verified" in msg for msg in check(data, profile).notes)


if __name__ == "__main__":
    main()
