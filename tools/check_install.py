"""Read-only check for OpenRaceMenuBackend files, active masters and old RaceMenu conflicts."""
import argparse
from dataclasses import dataclass, field
from datetime import datetime, time, timedelta
import hashlib
import json
import re
from pathlib import Path
import struct
import zlib
from zipfile import ZipFile, BadZipFile


DLLS = ("OpenRaceMenuBackend", "OpenRaceMenuNative", "OpenRaceMenu")
SCRIPTS = ("RaceMenuBase", "RaceMenuLoad", "RaceMenu", "RaceMenuPlugin", "NiOverride", "CharGen")
MASTERS = ("RaceMenu.esp", "RaceMenuPlugin.esp")
DISPLAY = "Textures/Interface/OpenRaceMenuBackend/ORMBackendSculpt.dds"
BLANK = "Textures/Interface/OpenRaceMenuBackend/ORMEmptyOverlay.dds"
PLUGIN_FILES = tuple(f"SKSE/Plugins/{s}.dll" for s in DLLS)
COMPANION = "SKSE/Plugins/OpenRaceMenu.dll"
STANDARD_BRIDGE = "SKSE/Plugins/OpenRaceMenuNative.dll"
COMPAT_BRIDGE = "SKSE/Plugins/skee64.dll"
COMPAT_FILES = tuple(COMPAT_BRIDGE if path == STANDARD_BRIDGE else path for path in PLUGIN_FILES)
COMMON_FILES = tuple(f"Scripts/{s}.pex" for s in SCRIPTS) + (DISPLAY, BLANK)
RUNTIME = PLUGIN_FILES + COMMON_FILES


# Fixed paths only. Never use an untrusted archive member to construct a Data path.
FRONTEND = ("Interface/racesex_menu.swf", "Interface/openrm/openrm.ini") + tuple(
    f"Interface/openrm/{name}.swf" for name in ("colorpicker", "details", "icons", "mesheditor",
    "presets", "shared", "skyui/bottombar", "skyui/buttonart", "spinner")) + tuple(
    f"Interface/translations/openracemenu_{language}.txt" for language in
    ("chinese", "czech", "english", "french", "german", "italian", "japanese", "polish", "russian", "spanish"))
# SHA256 of the ten concatenated binary SHA256 digests in lower-case path order.
MOVIES_101 = "36873a0e7f75d669c462ba025cdfbc8da3968667f889ecb874ff1320a3c2d5be"
MOVIES_13 = "a6af08b180d48cfccd972e226ab384e31735fe3b3330e6e467fb015df3dd219e"
MOVIES_14 = "cf06b6d64313a059d4f296d6ffc9d35b418c55cdaab34544719c68c31013024b"
MOVIES_15 = "024f0de87f502ff0f08bcf9142eb3d12d379c6b352ef44c23cc2e08c707fd536"
MOVIES_BACKEND = "9f9dc90fc7f5c992cc08d91f6ef1967e95916c3e3e152ba7812ea239656305ed"
MOVIES_16 = "2cf72d8dfd50ea04d7fe30fd3a28ab390d65ac808c332bced0b46b51b49ff82b"
MOVIE_LIMIT = 16 * 1024 * 1024


def menu_files(report, root, compare):
    """Check the loose editor independently of the companion and translations."""
    if (root / "Interface/openrm/skin.ini").is_file():
        report.notes.append("Optional OpenRaceMenu theme file present at Interface/openrm/skin.ini.")
    missing = []
    for name in FRONTEND:
        path = root / name
        if not path.is_file() or not path.stat().st_size:
            missing.append(name)
    core = [name for name in missing if not name.endswith(".txt")]
    if core:
        report.notes.append(
            f"OpenRaceMenu editor incomplete on disk. Missing {len(core)}/11 loose menu resources. "
            "Enable the interface included with 1.3 and later or the matching 1.0.1 UI for older builds, let it win interface "
            "conflicts, keep the three backend DLLs, deploy and restart Skyrim. "
            "Translations or a loaded DLL alone cannot display the editor.")
        if not compare:
            report.warnings.append("Missing loose UI resources (" + ", ".join(core) +
                                   "). Archived resources are unchecked.")
    if compare:
        return
    if missing:
        if not core:
            report.notes.append(f"Missing {len(missing)} loose translations. Check the active language.")
        return
    movies = hashlib.sha256()
    for item in sorted((p for p in FRONTEND if p.endswith(".swf")), key=str.casefold):
        path = root / item
        if path.stat().st_size > MOVIE_LIMIT:
            report.warnings.append(f"Skipped oversized menu file {item}")
            return
        with path.open("rb") as stream:
            movies.update(digest(stream))
    if movies.hexdigest() == MOVIES_101:
        report.notes.append("All ten loose OpenRaceMenu 1.0.1 SWFs match. Settings and translations are present.")
    elif movies.hexdigest() in (MOVIES_13, MOVIES_14, MOVIES_15, MOVIES_16, MOVIES_BACKEND):
        report.notes.append("All ten OpenRaceMenu backend UI files match, including the catalog picker.")
    else:
        report.notes.append("Loose interface files are present. The SWFs differ from OpenRaceMenu 1.0.1. "
                            "Use --frontend with the original ZIP to identify overrides.")


@dataclass
class FaceTiming:
    """Relate checks to the initial loading screen, never a later cell transition."""
    closing: str = ""
    first: str = ""
    ready: str = ""
    exact: str = ""
    recovery: tuple = ()
    caps: int = 0
    changed_cell: bool = False

    def event(self, stamp, msg):
        resumed = re.fullmatch(r"Game thread resumed with (\d{1,10}) queued scene tasks\. "
                               r"Executed (\d{1,3}) this pass(?: via (input frame|overdue input frame|SKSE))?"
                               r"(?:\. Wake wait (\d{1,10}) ms, execution (\d{1,10}) ms, worker rejections (\d{1,3}))?", msg)
        if resumed and not self.recovery and 0 < int(resumed[2]) <= min(128, int(resumed[1])):
            self.recovery = resumed.groups()
        if msg == "Menu Loading Menu opening":
            self.changed_cell = True
        elif msg == "Menu Loading Menu closing" and not self.changed_cell and not self.closing:
            self.closing = stamp
        elif msg == "Game thread wake limit reached. Waiting for an external frame" and not self.first:
            self.caps += 1

    def describe(self, report):
        if self.recovery:
            total, completed, route, wait, elapsed, misses = self.recovery
            via = f" via {route}" if route else ""
            report.notes.append(f"Game thread resumed{via} with {total} queued jobs. "
                                f"The first resumed pass ran {completed}.")
            if wait is not None:
                report.notes.append(f"First resumed batch waited {wait} ms and ran for {elapsed} ms. "
                                    f"Worker rejections before execution totaled {misses}.")
        if self.caps:
            where = "before the first player face check" if self.first else "without a player face check"
            suffix = "" if self.caps == 1 else "s"
            report.notes.append(f"Observed {self.caps} worker wake limit{suffix} {where}.")
        if not self.closing:
            return
        for label, stamp in (("First player face check", self.first), ("First complete face check", self.ready),
                             ("First exact dynamic mesh measurement", self.exact)):
            if not stamp:
                continue
            try:
                start = time.fromisoformat(self.closing)
                end = time.fromisoformat(stamp)
            except ValueError:
                continue
            # Backend lines contain a local clock only. Accept midnight
            # rollover, discard small backward jumps and ambiguous gaps.
            delta = datetime.combine(datetime.min.date(), end) - datetime.combine(datetime.min.date(), start)
            if delta < -timedelta(hours=12):
                delta += timedelta(days=1)
            if timedelta() <= delta < timedelta(hours=12):
                report.notes.append(f"{label} {delta.total_seconds():.3f} s after loading closed.")


def editor_result(report, directory, package=None):
    """Separate callback registration, delivery and editor startup in the latest logged opening."""
    started = opened = closed = delivered = False
    version = comparison = load = None
    requested = verified = None
    paint_slots = paint_check = None
    mesh = None
    mesh_repairs = 0
    seen_exact = at_close = False
    timing = FaceTiming()
    incomplete = False
    refreshes = 0
    face_request = re.compile(r"Player face load queued: (\d{1,10}) sculpt offsets, (\d{1,10}) custom sliders")
    paint_request = re.compile(r"Player paint load queued: (\d{1,10}) textured slots")
    paint_view = r"(\d{1,10})/(\d{1,10}) matched \((\d{1,10}) with skin\)"
    paint_pass = re.compile(r"Player paint check (\d{1,3}) at (loading menu close|game task): (\d{1,10}) saved, "
                            rf"third person {paint_view}, first person {paint_view}, "
                            r"deferred (true|false), updated (true|false)")
    mesh_pass = re.compile(r"Player face mesh check (\d{1,3}): (\d{1,10}) of (\d{1,10}) edited vertices match, "
                           r"(\d{1,10}) neutral, (\d{1,10}) other, (\d{1,6}) unavailable parts, "
                           r"(\d{1,6}) failed, (\d{1,6}) repairs, alternate head (true|false)")
    face_pass = re.compile(r"Player face load check (\d{1,3}): ([^,]{1,80}), matched (\d{1,10}) of "
                           r"(\d{1,10}) sculpt offsets, \d{1,6} active parts, \d{1,6} changed, "
                           r"(\d{1,6}) model refreshes, \d{1,10} inherited vertices")
    postponed = submitted = retried = False
    body = re.compile(r"Loaded (\d{1,20}) keyed body values and (\d{1,20}) appearance records, "
                      r"\d{1,20} empty names, (\d{1,20}) pending attachments, \d{1,20} equipment transforms to rebuild")
    restored = unavailable = faulted = False
    layers = inherited = 0
    mesh_status = None
    entries = releases = failed = 0
    counts = [0] * 6
    # Only the latest edit in the current editor and the latest read/write
    # in this world. A save can be logged after the menu has closed.
    camera = {}
    number = r"(-?\d{1,16}(?:\.\d{1,20})?(?:[eE][+-]?\d{1,3})?)"
    view = re.compile(rf"(Loaded|Changed|Saved|Restored) editor camera offsets x={number} y={number} z={number}")
    existing = None
    first_frame = re.compile(r"Sculpt editor began with (\d{1,7}) existing vertex offsets")
    activity = re.compile(r"Sculpt editor released with (\d{1,20}) geometry actions, (\d{1,20}) mask actions, "
                          r"(\d{1,20}) mirrored geometry actions, (\d{1,20}) backward steps, "
                          r"(\d{1,20}) forward steps, (\d{1,20}) rejected publishes")
    face = re.compile(r"Editor entry compared gameplay face: morphs (true|false), presets (true|false), "
                      r"weight (true|false), head parts (\d{1,3}), face texture (true|false), "
                      r"hair palette (true|false), tints (\d{1,3}), (?:preview tints (\d{1,3}), )?skipped slots (\d{1,3})")
    layer = re.compile(r"Face layer 00000014 on part [0-9A-Fa-f]{8}: editor entry true, replaced (?:true|false), "
                       r"inherited (\d{1,6}) vertices, updated (?:true|false)")
    refused = set()
    rejected_import = None
    last_record = ""
    pattern = re.compile(r"^\[\d\d:\d\d:\d\d\.\d{3}\] \[\s*\d+\s*\] \[.\] (.*)$")
    for line in log_lines(directory / "OpenRaceMenuBackend.log"):
        match = pattern.fullmatch(line)
        if not match:
            continue
        msg = match[1]
        stamp = line[1:13]
        if started and requested:
            timing.event(stamp, msg)
        if msg.startswith("OpenRaceMenuBackend v"):
            started = True
            last_record = ""
            rejected_import = None
            camera.clear()
            load = None
            requested = verified = None
            paint_slots = paint_check = None
            mesh = None
            mesh_repairs = 0
            seen_exact = at_close = False
            timing = FaceTiming()
            incomplete = False
            refreshes = 0
            postponed = submitted = retried = False
            version = re.fullmatch(r"OpenRaceMenuBackend v(\d+)-(\d+)-(\d+)-\d+"
                                   r"(?: \(Skyrim (?:1\.5\.97|VR 1\.4\.15, SKSEVR 2\.0\.12, VR Address Library 0\.328\.0)\))?", msg)
            opened = closed = delivered = False
            entries = releases = failed = 0
            counts = [0] * 6
            refused.clear()
        elif started and msg.startswith("SKEE co-save:"):
            last_record = ""
        elif started and re.fullmatch(r"Last SKEE record [0-9A-F]{8} v\d{1,10}", msg):
            last_record = msg
        elif started and (msg.startswith("Rejected SKEE co-save:") or msg == "Failed to read SKEE co-save"):
            # A later game load does not undo an earlier rejection. Keep the
            # last failure in this session, even if the editor then worked.
            detail = f" {last_record}." if last_record else ""
            rejected_import = (f"At {stamp} this session failed to import an original SKEE co-save.{detail} "
                               "Keep the original save pair. Visible tattoos alone cannot confirm migration.")
            last_record = ""
        elif started and (msg.startswith("New game: waiting for ") or body.fullmatch(msg)):
            # Loading an existing save in the same process invalidates evidence
            # from an earlier world, even when no new editor was opened yet.
            load = body.fullmatch(msg)
            camera.clear()
            requested = verified = None
            paint_slots = paint_check = None
            mesh = None
            mesh_repairs = 0
            seen_exact = at_close = False
            timing = FaceTiming()
            incomplete = False
            refreshes = 0
            opened = closed = delivered = submitted = postponed = retried = False
        elif started and (found := paint_request.fullmatch(msg)):
            paint_slots, paint_check = found[1], None
        elif started and paint_slots and (found := paint_pass.fullmatch(msg)):
            # A first-person model can have hands but no torso. Only slots
            # with a skin surface can match in either view.
            fields = found.groups()
            third, first = fields[3:6], fields[6:9]
            if all(int(matched) <= int(skin) <= int(total) for matched, total, skin in (third, first)):
                paint_check = fields
        elif started and (found := face_request.fullmatch(msg)):
            requested = found.groups()
            verified = None
            mesh = None
            mesh_repairs = 0
            seen_exact = at_close = False
            timing = FaceTiming()
            refreshes = 0
            incomplete = False
        elif started and requested and (found := face_pass.fullmatch(msg)):
            verified = found.groups()
            timing.first = timing.first or stamp
            if found[2] == "ready" and found[3] == found[4]:
                timing.ready = timing.ready or stamp
            mesh = None
            refreshes += int(found[5])
            incomplete = False
        elif started and requested and verified and (found := mesh_pass.fullmatch(msg)):
            number, same, edited, neutral, other, missing, failed_parts, repairs, alternate = found.groups()
            if number == verified[0] and int(same) + int(neutral) + int(other) == int(edited):
                mesh = (same, edited, neutral, other, missing, failed_parts, alternate)
                mesh_repairs += int(repairs)
                if same == edited and int(edited) and missing == failed_parts == "0":
                    seen_exact = True
                    timing.exact = timing.exact or stamp
        elif started and requested and re.fullmatch(r"Player face check \d{1,3} on main thread at loading menu close", msg):
            at_close = True
        elif started and requested and msg.startswith("Player face load incomplete."):
            incomplete = True
        elif started and msg in ("SKSE task on a loading worker. Holding scene changes for the game thread",
                                 "SKSE task on a worker. Holding scene changes for the game thread"):
            postponed = True
        elif started and msg == "Retrying deferred game task after a UI callback":
            retried = True
        elif started and msg.startswith("Game thread resumed with "):
            postponed = False
        elif started and msg in ("Restored actor updates submitted", "New game: actor updates submitted"):
            postponed = False
            submitted = True
        elif started and (found := view.fullmatch(msg)):
            action, *coords = found.groups()
            if (action in ("Loaded", "Saved") or (opened and not closed)) and all(
                    abs(float(n)) <= 1000 for n in coords):
                if action == "Changed":
                    camera.pop("Cleared", None)
                camera[action] = coords
        elif started and msg == "Menu RaceSex Menu opening":
            for key in ("Changed", "Cleared", "Restored", "Failed"):
                camera.pop(key, None)
            opened = True
            comparison = None
            restored = unavailable = faulted = False
            layers = inherited = 0
            mesh_status = None
            existing = None
            closed = delivered = False
            entries = releases = failed = 0
            counts = [0] * 6
            refused.clear()
        elif started and opened and not closed:
            if msg == "Menu RaceSex Menu closing":
                closed = True
            elif msg == "Editor camera offsets cleared":
                camera.pop("Changed", None)
                camera["Cleared"] = None
            elif msg.startswith(("Camera panel rejected editor offsets", "Could not refresh the Camera panel",
                                 "Could not synchronize the Camera panel", "Editor camera restore failed")):
                camera["Failed"] = None
            elif msg == "OpenRaceMenu accepted both slider and tint updates":
                delivered = True
                refused.clear()
            elif msg.startswith("OpenRaceMenu did not accept RSM_"):
                refused.add(msg.split()[-1])
            elif found := face.fullmatch(msg):
                comparison = found.groups()
            elif msg == "Editor entry has no eligible gameplay snapshot for this session":
                unavailable = True
            elif msg == "Editor entry restored changed gameplay face fields":
                restored = True
            elif msg.startswith("Editor entry check failed:"):
                faulted = True
            elif msg == "Editor entry waiting for selected face geometry":
                mesh_status = "waiting"
            elif mesh_status == "waiting" and (found := re.fullmatch(
                    r"Editor entry face geometry available on check ([1-8])", msg)):
                mesh_status = int(found[1])
            elif mesh_status == "waiting" and (msg.startswith("Editor entry geometry check failed:") or
                    msg == "Editor entry selected face geometry still unavailable after eight checks"):
                mesh_status = "failed"
            elif found := layer.fullmatch(msg):
                layers += 1
                inherited += int(found[1])
            elif msg.startswith("Sculpt editor opened with "):
                entries += 1
                existing = None
            elif entries > releases and (found := first_frame.fullmatch(msg)):
                existing = int(found[1])
            elif msg.startswith("Could not create the sculpt editor for "):
                failed += 1
            elif (released := activity.fullmatch(msg)) and releases < entries:
                releases += 1
                counts = [a + int(b) for a, b in zip(counts, released.groups())]
    if rejected_import:
        report.warnings.append(rejected_import)
    if version:
        logged = ".".join(version.groups())
        report.notes.append(f"The latest backend log starts with version {logged}.")
        target = re.fullmatch(r"(?:OpenRaceMenuBackend-(?:UI-)?|Open-Source-RaceMenu-)(\d+\.\d+(?:\.\d+)?)"
                              r"(?:-se-1\.5\.97|-(?:public-preview-)?fomod)?\.zip",
                              Path(package.filename or "").name, re.I) if package else None
        if target:
            expected = target[1] if target[1].count(".") == 2 else target[1] + ".0"
            if expected != logged:
                report.notes.append(f"This log cannot verify runtime behavior of the supplied {expected} package.")
    if load:
        labels = ("body value", "appearance record", "pending attachment")
        values = [f"{count} {label}{'' if count == '1' else 's'}" for count, label in zip(load.groups(), labels)]
        report.notes.append(f"The last logged co-save load read {values[0]}, {values[1]} and {values[2]}.")
    if paint_check:
        (number, stage, saved, third, third_total, third_skin,
         first, first_total, first_skin, deferred, updated) = paint_check
        slots = "slot" if saved == "1" else "slots"
        report.notes.append(f"Player paint check {number} at {stage} found {saved} saved {slots}. "
                            f"Third person matched {third}/{third_total} ({third_skin} with skin), "
                            f"first person matched {first}/{first_total} ({first_skin} with skin). "
                            f"Deferred {deferred}, updated {updated}. Check visibility in game.")
    elif paint_slots:
        slots = "slot" if paint_slots == "1" else "slots"
        report.notes.append(f"Player paint restoration queued for {paint_slots} textured {slots}. "
                            "No player paint check was logged.")
    if requested:
        report.notes.append(f"Player face restoration queued for {requested[0]} sculpt offsets and "
                            f"{requested[1]} custom sliders.")
        if verified:
            number, state, matched, total, _ = verified
            if state == "ready" and matched == total:
                report.notes.append(f"The last player face check matched {matched} of {total} sculpt offsets. "
                                    f"The backend requested {refreshes} model refreshes. Inspect the third-person head.")
            else:
                report.notes.append(f"Player face check {number} was still {state}. "
                                    f"Matched {matched} of {total} sculpt offsets.")
        else:
            report.notes.append("No player face check has been logged for this request.")
        timing.describe(report)
        if at_close:
            report.notes.append("The main thread checked the player's face when the loading menu closed.")
        if mesh:
            same, edited, neutral, other, missing, failed_parts, alternate = mesh
            report.notes.append(f"Third-person dynamic mesh had {same} of {edited} edited positions matching, "
                                f"{neutral} neutral and {other} other. Requested {mesh_repairs} reset repairs.")
            if missing != "0" or failed_parts != "0":
                report.warnings.append(f"The last dynamic mesh check had {missing} unavailable parts and "
                                       f"{failed_parts} failed checks.")
            elif seen_exact:
                report.notes.append("An exact dynamic mesh match was observed. Check the rendered face in game.")
            if other != "0":
                report.notes.append("Animations can move vertices between checks.")
            if alternate == "true":
                report.notes.append("The check used the attached head in place of the actor's cached node.")
        elif verified and int(requested[0]):
            report.notes.append("No matching third-person dynamic mesh measurement was logged.")
        if incomplete:
            report.warnings.append("The player face load checks ended without a complete match.")
    if submitted:
        report.notes.append("The backend submitted restored actor updates. Verify the appearance in game.")
    if retried:
        report.notes.append("A UI callback requested one more game-thread wake after loading.")
    if postponed:
        report.notes.append("A worker deferred scene changes. The log has no later game-thread "
                            "resumption message. This alone cannot establish a hang.")
    for action, coords in camera.items():
        if action == "Cleared":
            report.notes.append("The editor camera offsets were cleared.")
        elif action == "Failed":
            report.warnings.append("The Camera panel reported an update failure. Check the displayed offsets.")
        else:
            x, y, z = coords
            report.notes.append(f"{action} editor offsets for Horizontal {x}, Distance {y}, Height {z}.")
    if not opened:
        report.notes.append("No character editor opening recorded for the latest logged world.")
        return
    if comparison:
        labels = ("morphs", "preset indices", "weight", "head parts", "face texture", "hair palette", "tints",
                  "preview tints")
        changes = [key if value == "true" else f"{key} {value}" for key, value in zip(labels, comparison)
                   if value not in (None, "false", "0")]
        report.notes.append("Gameplay comparison at editor entry. Changed fields " +
                            (", ".join(changes) or "none") + f". Skipped tint slots {comparison[-1]}.")
    if restored:
        report.notes.append("The backend reported restoring changed gameplay fields. Verify the result on screen.")
    if unavailable and not comparison:
        report.notes.append("No eligible gameplay snapshot at editor entry. This can be expected on New Game.")
    if faulted:
        report.warnings.append("Editor entry check failed. Inspect the backend log before saving the test character.")
    if isinstance(mesh_status, int):
        report.notes.append(f"The selected face geometry became available on check {mesh_status}.")
    elif mesh_status == "failed":
        report.warnings.append("The delayed face geometry check failed. Inspect the face before saving.")
    elif mesh_status == "waiting":
        report.notes.append("Editor entry waited for face geometry. No later result was recorded. "
                            "An edit or menu change can cancel the check.")
    if layers:
        report.notes.append(f"Player face layers refreshed at editor entry {layers}. "
                            f"Already edited vertices carried over {inherited}.")
    if refused:
        names = ", ".join(sorted(refused))
        report.warnings.append(f"Last logged character editor rejected {len(refused)} UI updates ({names}). "
                               "This session may predate a new deployment. Recheck after a fresh launch.")
    if delivered:
        report.notes.append("The last logged editor accepted slider and tint updates.")
    if failed:
        report.warnings.append(f"The latest character menu recorded {failed} failed Sculpt starts. "
                               "Check the renderer, private DDS and editor resource messages.")
    if entries:
        report.notes.append(f"The last logged editor entered Sculpt {entries} time(s). Confirm the preview visually.")
        if existing is not None:
            report.notes.append(f"The latest Sculpt session began with {existing} existing vertex offsets. "
                                "This count predates any actions in that session.")
    if releases:
        geometry, masks, mirrored, back, forward, rejected = counts
        report.notes.append(f"Recorded {releases} native Sculpt releases. Geometry actions {geometry}, "
                            f"mask actions {masks}, mirrored geometry actions {mirrored}, "
                            f"backward steps {back}, forward steps {forward}.")
        if rejected:
            report.warnings.append(f"The backend rejected {rejected} Sculpt updates after the head or offsets changed.")
    if closed:
        report.notes.append("Character menu closure was recorded.")
    if not delivered and not entries and not refused:
        report.notes.append("Editor opening recorded. Callback registration alone cannot establish UI delivery.")


def _inflate_swf(data, size):
    if not 0 < size <= MOVIE_LIMIT:
        raise ValueError("Invalid SWF expansion size")
    stream = zlib.decompressobj()
    expanded = stream.decompress(data, size + 1)
    if len(expanded) != size or not stream.eof or stream.unused_data or stream.unconsumed_tail:
        raise ValueError("Invalid SWF compression")
    return expanded


def _swf_body(raw):
    signature, version, size = struct.unpack_from("<3sBI", raw)
    if signature not in (b"FWS", b"CWS") or version != 10 or not 8 < size <= MOVIE_LIMIT:
        raise ValueError("Unsupported SWF")
    body = memoryview(raw)[8:]
    if signature == b"CWS":
        body = memoryview(_inflate_swf(body, size - 8))
    if len(body) != size - 8:
        raise ValueError("Incorrect SWF length")
    return body


def _swf_tag(data):
    header, = struct.unpack_from("<H", data)
    length, start = header & 63, 2
    if length == 63:
        length, = struct.unpack_from("<I", data, 2)
        start = 6
    if start + length > len(data):
        raise ValueError("Truncated SWF tag")
    return header >> 6, data[start:start + length], data[start + length:]


def _matrix_end(data, offset):
    # Gradients use a bit-packed optional scale, rotation and translation.
    bit = offset * 8

    def read(width):
        nonlocal bit
        value = 0
        for _ in range(width):
            value = (value << 1) | ((data[bit // 8] >> (7 - bit % 8)) & 1)
            bit += 1
        return value

    for _ in range(2):
        if read(1):
            count = read(5)
            bit += 2 * count
    count = read(5)
    return (bit + 2 * count + 7) // 8


def _shape_recolor(tag, original, deployed):
    # Locate colors from the pinned reference only. Compare every other byte,
    # including character ID, bounds, path data and gradient control points.
    if len(original) != len(deployed):
        return False
    normalized = bytearray(deployed)
    channels = 4 if tag in (32, 83) else 3

    def color(pos):
        normalized[pos:pos + channels] = original[pos:pos + channels]
        return pos + channels

    pos = 2 + (5 + 4 * (original[2] >> 3) + 7) // 8
    if tag == 83:  # DefineShape4 also has edge bounds and flags.
        pos += (5 + 4 * (original[pos] >> 3) + 7) // 8 + 1
    fills = original[pos]
    pos += 1
    if fills == 255:
        return False
    for _ in range(fills):
        kind = original[pos]
        pos += 1
        if kind == 0:  # Solid
            pos = color(pos)
        elif kind in (16, 18, 19):  # Linear, radial, focal radial
            pos = _matrix_end(original, pos)
            stops = original[pos] & 15
            pos += 1
            for _ in range(stops):
                pos = color(pos + 1)
            if kind == 19:
                pos += 2
        else:
            return False
    # Keep LINESTYLE2 and any later style changes byte-identical.
    if tag != 83:
        lines = original[pos]
        if lines == 255:
            return False
        pos += 1
        for _ in range(lines):
            pos = color(pos + 2)
    return pos < len(original) and normalized == original


def _same_timeline(reference, deployed, depth=0):
    if depth > 12:
        return False
    while reference and deployed:
        code, a, reference = _swf_tag(reference)
        other, b, deployed = _swf_tag(deployed)
        if code != other:
            return False
        if code == 0:
            return not (a or b or reference or deployed)
        if a == b:
            continue
        if code == 39:  # DefineSprite, including its own nested timeline
            if a[:4] != b[:4] or not _same_timeline(a[4:], b[4:], depth + 1):
                return False
        elif code in (2, 22, 32, 83):
            if not _shape_recolor(code, a, b):
                return False
        elif code == 36 and a[:7] == b[:7] and a[2] == 5:
            # The two lossless ARGB bitmaps in 1.0.1 keep their IDs and dimensions.
            width, height = struct.unpack_from("<HH", a, 3)
            _inflate_swf(b[7:], width * height * 4)
        elif code != 9 or len(b) != 3:  # SetBackgroundColor
            return False
    return False


def presentation_only(reference, deployed):
    """Compare against a pinned original. Unknown tag changes fail closed."""
    try:
        a, b = _swf_body(reference), _swf_body(deployed)
        start = (5 + 4 * (a[0] >> 3) + 7) // 8 + 4  # Stage bounds, rate and frame count
        return a[:start] == b[:start] and _same_timeline(a[start:], b[start:])
    except (ValueError, IndexError, struct.error, zlib.error):
        return False


def check_frontend(report, root, package, prefix=""):
    wanted = {(prefix + path).casefold(): path for path in FRONTEND}
    entries = {}
    for item in package.infolist():
        key = item.filename.replace("\\", "/").casefold()
        if key not in wanted:
            continue
        if key in entries or not 0 < item.file_size <= MOVIE_LIMIT:
            report.errors.append(f"Duplicate or invalid frontend reference for {wanted[key]}")
            return
        entries[key] = item
    if entries.keys() != wanted.keys():
        report.errors.append("Frontend ZIP lacks " + ", ".join(wanted[k] for k in sorted(wanted.keys() - entries.keys())))
        return
    movies = hashlib.sha256()
    hashes = {}
    for key, entry in sorted(entries.items()):
        with package.open(entry) as reference:
            hashes[key] = digest(reference)
        if key.endswith(".swf"):
            movies.update(hashes[key])
    trusted = movies.hexdigest() in (MOVIES_101, MOVIES_13, MOVIES_14, MOVIES_15, MOVIES_16, MOVIES_BACKEND)
    matched = translations = 0
    for key, entry in sorted(entries.items()):
        movie = key.endswith(".swf")
        path = root / wanted[key]
        if not path.is_file() or not path.stat().st_size:
            report.errors.append(f"Missing loose frontend file {wanted[key]}")
            continue
        if path.stat().st_size == entry.file_size:
            with path.open("rb") as deployed:
                if digest(deployed) == hashes[key]:
                    matched += 1
                    if key.endswith(".txt"):
                        translations += 1
                    continue
        if movie and trusted and path.stat().st_size <= MOVIE_LIMIT:
            with path.open("rb") as deployed:
                data = deployed.read(MOVIE_LIMIT + 1)
            if len(data) <= MOVIE_LIMIT and presentation_only(package.read(entry), data):
                report.warnings.append(f"Possible UI reskin or repack for {wanted[key]}. "
                                         "Timeline and scripts match the reference. Verify visuals in game.")
                continue
        # Translations and the menu configuration can be customized.
        (report.errors if movie else report.warnings).append(f"Frontend file differs for {wanted[key]}")
    if not trusted:
        report.warnings.append("Reference SWFs differ from both known OpenRaceMenu interfaces.")
    report.matched += matched
    report.notes.append(f"Matched {matched}/{len(wanted)} loose interface files. "
                        "The main backend ZIP supplies the companion DLL. Archived UI files are unchecked.")
    if matched - translations == 11 and translations < 10 and trusted:
        report.notes.append(
            f"All 11 editor resources match the reference. Translation files matched {translations}/10. "
            "The editor falls back to English for missing translation entries.")


def text(data):
    try:
        return data.decode("utf-8-sig")
    except UnicodeError:
        return data.decode("cp1252", errors="replace")


def active_plugins(path):
    lines = [line.strip() for line in text(path.read_bytes()).splitlines()]
    # In Skyrim SE an unstarred plugin in plugins.txt can be disabled.
    return [line[1:].strip().casefold() for line in lines if line.startswith("*")]


def masters(path):
    """Only the TES4 header is needed. Ignore the records and assets."""
    with path.open("rb") as f:
        header = f.read(24)
        if len(header) != 24 or header[:4] != b"TES4":
            raise ValueError("invalid TES4 header")
        size, flags = struct.unpack_from("<II", header, 4)
        if size > 4 * 1024 * 1024 or flags & 0x40000:
            raise ValueError("unsupported TES4 header")
        data = f.read(size)
    if len(data) != size:
        raise ValueError("incomplete TES4 header")
    pos, found, extended = 0, [], None
    while pos < size:
        if size - pos < 6:
            raise ValueError("incomplete field header")
        tag, length = struct.unpack_from("<4sH", data, pos)
        pos += 6
        if extended is not None:
            length, extended = extended, None
        if length > size - pos:
            raise ValueError("incomplete field")
        if tag == b"XXXX":
            if length != 4:
                raise ValueError("invalid extended field length")
            extended, = struct.unpack_from("<I", data, pos)
        elif tag == b"MAST":
            found.append(text(data[pos:pos + length].rstrip(b"\0")).casefold())
        pos += length
    if extended is not None:
        raise ValueError("missing extended field")
    return found


def digest(stream):
    result = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(block)
    return result.digest()


def archive_owners(root, archives):
    """Read Vortex's deployment record once. Verify identity where hard links are available."""
    manifest = root / "vortex.deployment.json"
    if not archives or not manifest.is_file():
        return []
    try:
        if manifest.stat().st_size > 192 * 1024 * 1024:
            return ["Skipped unusually large Vortex deployment manifest."]
        with manifest.open("r", encoding="utf-8-sig") as stream:
            info = json.load(stream)
        if not isinstance(info, dict) or info.get("gameId") != "skyrimse":
            return ["Ignored an unrelated deployment manifest."]
        target = Path(info["targetPath"])
        if not target.is_absolute() or target != root.absolute():
            return ["Ignored Vortex records for another Data directory."]
        stage = Path(info["stagingPath"])
        if not stage.is_absolute() or stage.drive.startswith("\\\\") or ".." in stage.parts:
            return ["Ignored an invalid Vortex staging path."]
        names = {path.name.casefold(): path for path in archives}
        records = info["files"]
        if not isinstance(records, list):
            raise ValueError("expected a file list")
        notes = []
        for record in records:
            if not isinstance(record, dict) or record.get("target"):
                continue
            path = names.get(str(record.get("relPath", "")).casefold())
            source = record.get("source")
            if (path is None or not isinstance(source, str) or not source or
                    source.endswith((".", " ")) or any(ord(c) < 32 or c in "/\\:" for c in source)):
                continue
            staged = stage / source / path.name
            try:
                same = staged.samefile(path)
            except OSError:
                same = False
            if same:
                notes.append(f"Vortex source for {path.name} is {source}. Same file at {staged}.")
            else:
                notes.append(f"Vortex lists {source} for {path.name}. The staging file identity is unconfirmed.")
        return notes
    except (OSError, ValueError, TypeError, KeyError, RecursionError):
        return ["Vortex deployment metadata could not be verified."]


@dataclass
class Report:
    errors: list = field(default_factory=list)
    warnings: list = field(default_factory=list)
    notes: list = field(default_factory=list)
    matched: int = 0

    def compare(self, root, paths, package, prefix=""):
        # Only record files for which both sides of the comparison exist.
        compared = {}
        for rel in paths:
            path = root / rel
            if not path.is_file() or not path.stat().st_size:
                self.errors.append(f"Missing or empty file {rel}")
                continue
            if package is None:
                continue
            try:
                entry = package.getinfo(prefix + rel)
            except KeyError:
                self.errors.append(f"Reference ZIP lacks {prefix}{rel}")
                continue
            compared[rel] = False
            if path.stat().st_size == entry.file_size:
                with package.open(entry) as original, path.open("rb") as installed:
                    if digest(original) == digest(installed):
                        compared[rel] = True
                        self.matched += 1
                        continue
            self.errors.append(f"Installed file differs from {Path(package.filename).name} for {rel}")
        return compared

    def preview_override(self, root):
        # The standalone and bundled clients can both report version 1.0.1.
        # Inspect only a mismatched companion and never load the DLL.
        path = root / COMPANION
        limit = 16 * 1024 * 1024
        try:
            size = path.stat().st_size
            if size > limit:
                return
            with path.open("rb") as stream:
                image = stream.read(size + 1)
        except OSError:
            # The original mismatch still stands if a deployment replaces it.
            return
        if (len(image) == size and image.startswith(b"MZ") and
                b"SKEE could not load this preset" in image and b"ORM_GetPreviewAPI" not in image):
            self.errors.append(f'{COMPANION} contains the standalone preview error "SKEE could not load this preset". '
                               'Let the bundled OpenRaceMenu.dll for your Skyrim version win file conflicts, '
                               'then restart Skyrim.')

    def compare_fomod(self, root, package):
        self.compare(root, COMMON_FILES, package, "Common/")
        compat = (root / COMPAT_BRIDGE).exists()
        if compat and (root / STANDARD_BRIDGE).exists():
            self.errors.append("Both OpenRaceMenuNative.dll and skee64.dll are present. Enable only one bridge.")
            return
        # The filename alone cannot establish that this is our bridge.
        # Require an exact match for all three DLLs from a single selection.
        files = COMPAT_FILES if compat else PLUGIN_FILES
        suffix = "Compat/" if compat else "/"
        matches = []
        companions = set()
        targets = [("Legacy", "1.5.97"), ("Modern", "1.6.640 through 1.7.x")]
        if not compat and "VR/SKSE/Plugins/OpenRaceMenuBackend.dll" in package.namelist():
            targets.append(("VR", "VR 1.4.15"))
        for folder, version in targets:
            candidate = Report()
            compared = candidate.compare(root, files, package, folder + suffix)
            if COMPANION in compared:
                companions.add(compared[COMPANION])
            if not candidate.errors:
                matches.append(version)
        if len(matches) != 1:
            if compat:
                self.errors.append("Unable to verify skee64.dll as the matching compatibility bridge. "
                                   "Do not install original RaceMenu or rename the standard bridge.")
            self.errors.append("Expected exactly one matching FOMOD runtime. Check all three backend DLLs "
                               "for missing files, overrides or a mix of Skyrim versions.")
            if companions == {False}:
                self.preview_override(root)
            return
        self.matched += len(files)
        self.notes.append(f"All three DLLs match the FOMOD selection for Skyrim {matches[0]}.")
        if matches[0].startswith("VR") and (root / "SKSE/Plugins/skeevr.dll").exists():
            self.errors.append("Conflicting skeevr.dll is present in the VR profile.")
        if compat:
            self.notes.append("Verified skee64.dll against the FOMOD compatibility bridge.")


def check_obody_script(report, path):
    from papyrus import Script
    try:
        if path.stat().st_size > 2 * 1024 * 1024:
            raise ValueError("unusually large script")
        script = Script(path)
        if any(call == ("nioverride", "setbodymorph", 4) and dispatch[0] == 25
               for call, dispatch in zip(script.calls, script.dispatch)):
            report.notes.append("OBodyNative.pex calls NiOverride.SetBodyMorph. "
                                "This is a required RaceMenu script API even without an ESP master.")
    except (OSError, ValueError, struct.error) as ex:
        report.warnings.append(f"Could not check OBodyNative.pex ({ex})")


def log_lines(path):
    with path.open("rb") as stream:
        size = 32 * 1024 * 1024
        data = stream.read(size + 1)
        if len(data) > size:
            raise ValueError(f"{path.name} exceeds 32 MiB")
    return text(data).splitlines()


def obody_exchange(directory):
    """Compare both startup records and the exchange. Backend stamps omit the date."""
    backend = directory / "OpenRaceMenuBackend.log"
    records = log_lines(backend)
    # Anchor the final line to the file's local modification time, then walk
    # backwards over any midnight rollover. Copied or unrelated logs can fail.
    when = datetime.fromtimestamp(backend.stat().st_mtime)
    start = offered = None
    stamp = re.compile(r"^\[(\d\d:\d\d:\d\d\.\d{3})\] \[\s*(\d+)\s*\] \[.\] (.*)$")
    last = True
    for line in reversed(records):
        match = stamp.match(line)
        if not match:
            continue
        current = datetime.combine(when.date(), time.fromisoformat(match[1]))
        if current - when > timedelta(hours=12):
            current -= timedelta(days=1)
        if last and abs((when - current).total_seconds()) > 300:
            raise ValueError("backend timestamp does not match its file date")
        when, last = current, False
        if match[3].startswith("OpenRaceMenuBackend v"):
            start = (current, match[2])
            break
        if match[3].strip().casefold() == "provided native interfaces to obody":
            offered = (current, match[2])
    if not start or not offered:
        raise ValueError("no backend startup and OBody interface offer in the latest session")

    client = re.compile(r"^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})\] \[Global\] \[info\] "
                        r"\[(\d+)\] \[[^]]+\] (.*)$")
    loaded = request = None
    applied = clothed = 0
    for line in log_lines(directory / "OBody.log"):
        match = client.match(line)
        if not match:
            continue
        message = match[3]
        if message.startswith("OBody ") and " is loading" in message:
            loaded = (datetime.fromisoformat(match[1]), match[2])
            request, applied, clothed = None, 0, 0
        elif message.strip() == "BodyMorph Version 5":
            request = (datetime.fromisoformat(match[1]), match[2])
        elif request and message.startswith("Applying preset"):
            applied += 1
        elif request and message.startswith("Applied clothed preset to actor "):
            clothed += 1
    if not loaded or not request or loaded[1] != start[1] or request[1] != offered[1] or (
            abs((loaded[0] - start[0]).total_seconds()) > 120 or
            abs((request[0] - offered[0]).total_seconds()) > 0.1):
        raise ValueError("startup, thread, time or BodyMorph version mismatch")
    return (f"Logs agree on the OBody BodyMorph v5 exchange at {request[0].isoformat(' ', timespec='milliseconds')} "
            f"on thread {request[1]}. OBody logged {applied} preset request{'s' if applied != 1 else ''} and "
            f"{clothed} clothed preset application{'s' if clothed != 1 else ''} afterwards. "
            "This describes that session only. Visual results are unverified.")


def check(root, profile=None, package=None, addon=None, *, check_refs=False, frontend=None, logs=None):
    report = Report()
    if not root.is_dir():
        report.errors.append("Data directory is unavailable")
        return report
    # Versions through 0.12 used only the Sculpt seed.
    legacy = package and re.fullmatch(r"OpenRaceMenuBackend-0\.(?:[0-9]|1[0-2])\.\d+\.zip",
                                      Path(package.filename or "").name, re.I)
    names = RUNTIME[:-1] if legacy and BLANK not in package.namelist() else RUNTIME
    master_prefix = ""
    if package and "fomod/ModuleConfig.xml" in package.namelist():
        report.compare_fomod(root, package)
        if addon is None:
            addon = package
            master_prefix = "Masters/"
    else:
        compared = report.compare(root, names, package)
        if compared.get(COMPANION) is False:
            report.preview_override(root)
        if (root / COMPAT_BRIDGE).exists():
            report.errors.append("Unverified skee64.dll. Supply the matching FOMOD with --package to check "
                                 "the compatibility bridge. Do not install both bridge filenames.")
    bundled = package is not None and any(n.casefold().startswith("common/interface/") for n in package.namelist())
    menu_files(report, root, frontend is not None or bundled)
    if frontend is not None:
        check_frontend(report, root, frontend)
    elif bundled:
        check_frontend(report, root, package, "Common/")
    if logs is not None:
        try:
            editor_result(report, logs, package)
        except (OSError, ValueError) as ex:
            report.warnings.append(f"Editor log unavailable ({ex})")
    for name in ("OpenBodyMorph.dll", "OpenBodyMorphNative.dll"):
        if (root / "SKSE/Plugins" / name).exists():
            report.warnings.append(f"{name} is present. Check for a second body morph provider.")
    available = {p.name.casefold(): p for p in root.iterdir()
                 if p.suffix.casefold() in (".esm", ".esl", ".esp") and p.is_file()}
    if profile is not None:
        active = active_plugins(profile)
        if not active:
            report.warnings.append("No starred plugins in the supplied plugins.txt. Check the active profile.")
    else:
        active = list(available)
        report.notes.append("No plugins.txt supplied. Checking all visible plugin files without order checks.")
    positions = {name: i for i, name in enumerate(active)}
    used = []
    archives = []
    for name in MASTERS:
        bsa = root / Path(name).with_suffix(".bsa")
        if bsa.is_file():
            archives.append(bsa)
            report.notes.append(f"Archive present at {bsa.absolute()}. Runtime use requires separate evidence.")
            if name.casefold() in positions:
                report.warnings.append(f"{bsa.name} may load with {name}, including from a separate repack.")
            else:
                report.notes.append(f"{name} is absent from the checked plugin list.")
        if name.casefold() not in positions:
            continue
        seq = f"SEQ/{Path(name).stem}.seq"
        report.compare(root, (name, seq), addon, master_prefix)
        used.append(name)
    report.notes.extend(archive_owners(root, archives))
    if used:
        label = "Active" if profile is not None else "Visible"
        report.notes.append(label + " compatibility filenames include " + ", ".join(used))
        if addon is None:
            report.notes.append("Use --masters with the optional ZIP to check the identity of these plugins.")
    count = 0
    for key in positions:
        path = available.get(key)
        if not path:
            continue
        try:
            needs = masters(path)
            count += 1
        except (ValueError, OSError) as ex:
            report.warnings.append(f"Could not inspect {path.name} ({ex})")
            continue
        for name in MASTERS:
            dep = name.casefold()
            if dep not in needs:
                continue
            report.notes.append(f"{path.name} requires {name}")
            if dep not in positions or dep not in available:
                report.errors.append(f"{path.name} lacks active master {name}")
            elif profile is not None and positions[dep] >= positions[key]:
                report.errors.append(f"{name} must load before {path.name}")
        if check_refs and any(name.casefold() in needs for name in MASTERS):
            from master_references import issue, references
            try:
                targets = references(path, needs)
            except (ValueError, OSError) as ex:
                report.warnings.append(f"Incomplete reference check for {path.name} ({ex})")
                continue
            report.notes.append(f"{path.name} has {len(targets)} distinct references in record headers, "
                                "form lists and supported VMAD properties. Other fields and script code are unchecked.")
            for target in sorted(targets, key=lambda x: (x.master, x.local, x.alias, x.source)):
                problem = issue(target)
                if problem:
                    report.errors.append(f"{path.name} references {target.master} {target.local:06X} "
                                         f"through {target.source} ({problem} in the optional masters)")
    report.notes.append(f"Checked {count} visible plugin headers for RaceMenu ESP master declarations. "
                        "DLL and script dependencies are separate.")
    if (root / "SKSE/Plugins/OBody.dll").is_file():
        report.notes.append("OBody.dll is present. OBody NG requires the RaceMenu BodyMorph interface at runtime.")
        if logs is None:
            report.notes.append("Use --logs with the SKSE log directory to check the recorded exchange.")
    script = root / "Scripts/OBodyNative.pex"
    if script.is_file():
        check_obody_script(report, script)
    if logs is not None and ((root / "SKSE/Plugins/OBody.dll").is_file() or (logs / "OBody.log").is_file()):
        try:
            report.notes.append(obody_exchange(logs))
        except (OSError, ValueError, OverflowError) as ex:
            report.warnings.append(f"OBody runtime exchange unverified ({ex})")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, required=True, help="Visible Skyrim Data directory")
    parser.add_argument("--plugins", type=Path, help="Active Skyrim SE plugins.txt")
    parser.add_argument("--package", type=Path, help="Standalone ZIP or combined FOMOD. The FOMOD is required "
                        "to verify the optional skee64.dll bridge.")
    parser.add_argument("--masters", type=Path, help="Optional masters ZIP for active ESP and SEQ checks")
    parser.add_argument("--frontend", type=Path, help="Check loose interface files against the OpenRaceMenu 1.0.1 ZIP")
    parser.add_argument("--logs", type=Path, help="SKSE log folder for editor delivery, Sculpt entry and the OBody exchange")
    parser.add_argument("--references", action="store_true",
                        help="Check explicit references in hard dependents against the optional master records")
    parser.add_argument("--strict", action="store_true", help="Return an error on warnings too")
    args = parser.parse_args()
    from contextlib import ExitStack
    try:
        with ExitStack() as contexts:
            package = contexts.enter_context(ZipFile(args.package)) if args.package else None
            addon = contexts.enter_context(ZipFile(args.masters)) if args.masters else None
            frontend = contexts.enter_context(ZipFile(args.frontend)) if args.frontend else None
            report = check(args.data, args.plugins, package, addon, check_refs=args.references,
                           frontend=frontend, logs=args.logs)
    except (OSError, BadZipFile, RuntimeError) as ex:
        parser.error(str(ex))
    for msg in report.notes:
        print(msg)
    for msg in report.warnings:
        print("Warning -", msg)
    for msg in report.errors:
        print("Error -", msg)
    def count(n, noun):
        return f"{n} {noun}" if n == 1 else f"{n} {noun}s"
    print(", ".join((count(report.matched, "matching file"), count(len(report.warnings), "warning"),
                     count(len(report.errors), "error"))) + ".")
    return int(bool(report.errors or (report.warnings and args.strict)))


if __name__ == "__main__":
    raise SystemExit(main())
