"""Exercise a read-only LOOK replay with two actors and invalid records."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from SaveComparisonTests import fixture, record, section, words, tag


def exercise(client):
    player = {"transforms": [
        {"node": "HDT Weapon", "firstPerson": True, "keys": [
            {"name": "NodeDestination", "values": [
                {"key": 40, "type": 2, "index": -1, "data": "MOV Weapon"}]},
            {"name": "Empty", "values": []}]}]}
    sample = fixture(2, 1, player=player)
    container = b"SKSE" + words(1, 0, 0, 1)
    def make(*rows):
        return container + section(tag("ORMB"), *rows)
    look = record("LOOK", words(20) + b"\0{}")
    with TemporaryDirectory() as tmp:
        path = Path(tmp) / "Tést transforms.skse"
        def run(data, expected=None):
            path.write_bytes(data)
            written = path.stat().st_mtime_ns
            result = subprocess.run([client, "--cosave", path], capture_output=True, timeout=25)
            assert (result.returncode == 0) == (expected is not None), (result.returncode, result.stderr, result.stdout)
            if expected is not None:
                assert expected in result.stdout, result.stdout
            assert path.stat().st_mtime_ns == written and path.read_bytes() == data
            assert list(path.parent.iterdir()) == [path]
        run(sample, b"actors=2 nodes=2 owners=3 scales=1 destinations=1")
        run(make(look), b"actors=0 nodes=0")
        run(fixture(2, 1, changed=True), b"actors=1 nodes=1 owners=1 scales=0")
        for data in (sample[:-1], sample + b"X", make(look, look), make(record("PLAN", words(5)), look),
                     make(record("LOOK", b"")), make(record("LOOK", words(0) + b"\1{}")),
                     make(record("LOOK", words(20) + b"\2{}")), make(record("LOOK", words(20) + b"\0{")),
                     make(record("LOOK", words(20) + b"\1{}", version=2))):
            run(data)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O for verification")
    exercise(Path(sys.argv[1]).resolve())
