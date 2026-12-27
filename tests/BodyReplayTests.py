"""Verify the separate consumer on synthetic BODY and BNAM records."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

from SaveComparisonTests import fixture, record, section, words, tag, counted


def exercise(client):
    sample = fixture(2, 1)
    empty = record("BODY", b"OBM1" + words(1, 0))
    names = record("BNAM", words(1, 20) + counted("Empty"))
    container = b"SKSE" + words(1, 0, 0, 1)
    def own(*rows):
        return container + section(tag("ORMB"), *rows)

    with TemporaryDirectory() as tmp:
        path = Path(tmp) / "Tést body.skse"
        def run(data, ok):
            path.write_bytes(data)
            written = path.stat().st_mtime_ns
            result = subprocess.run([client, "--cosave", path], capture_output=True, timeout=20)
            assert (result.returncode == 0) == ok, (result.returncode, result.stderr, result.stdout)
            if ok:
                assert b"BODY and optional BNAM bytes preserved" in result.stdout
            assert path.stat().st_mtime_ns == written and path.read_bytes() == data
            assert list(path.parent.iterdir()) == [path]
        run(sample, True)
        run(own(empty), True)
        run(own(empty, names), True)
        for data in (sample[:-1], sample + b"x", sample.replace(b"OBM1", b"BAD1"),
                     own(names), own(empty, names, names), own(empty, empty),
                     own(record("PLAN", words(3)), empty), own(empty, record("BNAM", b"x")),
                     own(empty, record("BNAM", words(0), version=2))):
            run(data, False)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O for verification")
    exercise(Path(sys.argv[1]).resolve())
