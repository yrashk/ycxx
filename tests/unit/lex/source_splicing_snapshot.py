"""Check restored source maps with distinct phase-2 rules and identical input bytes."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def check_order(probe, first, second):
    with tempfile.TemporaryDirectory(prefix="ycxx-splice-snapshot-") as temp:
        cache = Path(temp)
        env = os.environ | {"YCXX_ENGINE_SNAPSHOT_DIR": temp}

        def run(mode):
            subprocess.run([probe, mode], env=env, check=True, timeout=20)
            return {path: path.stat().st_ino for path in cache.glob("*.source")}

        initial = run(first)
        assert len(initial) == 1, initial
        combined = run(second)
        assert len(combined) == 2 and initial.items() <= combined.items(), combined
        assert run(first) == combined
        assert run(second) == combined

        # A valid snapshot under the wrong mode's path must be rejected by the query store.
        first_path, = initial
        second_path, = combined.keys() - initial.keys()
        first_contents = first_path.read_bytes()
        correct = second_path.read_bytes()
        assert first_contents != correct
        misplaced = cache / "misplaced"
        misplaced.write_bytes(first_contents)
        misplaced.replace(second_path)
        repaired = run(second)
        assert repaired.keys() == combined.keys()
        assert repaired[first_path] == initial[first_path] and first_path.read_bytes() == first_contents
        assert second_path.read_bytes() == correct
        assert run(first) == repaired
        assert run(second) == repaired


if __name__ == "__main__":
    probe = Path(sys.argv[1]).resolve()
    check_order(probe, "allow_whitespace", "adjacent")
    check_order(probe, "adjacent", "allow_whitespace")
