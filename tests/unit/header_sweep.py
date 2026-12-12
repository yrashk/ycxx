"""Smoke check of tools/header-sweep (#787, #3714): a few rows of each mode pass and print one row each.

The full sweep is a measurement, not a gate: its rows fail until the compiler supports what the
programs use. This test runs programs that pass today, so the script itself keeps working.
"""
import platform
import subprocess
import sys
from pathlib import Path


def sweep(ycxx, *args):
    script = Path(__file__).resolve().parents[2] / 'tools/header-sweep/header-sweep'
    proc = subprocess.run([sys.executable, '-B', str(script), '--ycxx', ycxx, '--jobs', '2', *args],
                          capture_output=True, text=True, timeout=900)
    assert proc.returncode == 0, (args, proc.stdout, proc.stderr)
    return proc.stdout.splitlines()


def main():
    ycxx = sys.argv[1]
    rows = sweep(ycxx, 'alone', '--gate', 'object', 'vector', 'string')
    assert rows == ['string\tpass\t', 'vector\tpass\t'], rows
    # PARITY: #776, #639: the used and multi modes are measured on x86-64 Linux first; the macOS
    # header matrix and the ISA parity issue bring them to macOS and AArch64 Linux.
    if platform.system() != 'Linux' or platform.machine() not in ('x86_64', 'AMD64'):
        return 0
    rows = sweep(ycxx, 'used', 'multi', '--format', 'md', 'vector', 'string', 'two-tu')
    assert rows[:2] == ['| program | result | first diagnostic |', '|---|---|---|'], rows
    assert sorted(rows[2:]) == ['| `multi/two-tu` | pass |  |', '| `used/string` | pass |  |',
                                '| `used/vector` | pass |  |'], rows
    return 0


if __name__ == '__main__':
    sys.exit(main())
