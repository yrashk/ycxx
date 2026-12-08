"""Compile the portable variant transfer contract with one toolchain."""

import subprocess
from pathlib import Path


def check_variant_transfer(compiler, include, directory):
    path = directory / "variant-transfer.cpp"
    path.write_text(Path(__file__).with_suffix('.cpp').read_text())
    flags = [*compiler, "-I", str(include), "-fsyntax-only"]
    for destructor, transfer in ((0, 0), (0, 1), (1, 0), (1, 1)):
        modes = [f"-DTHROWING_DESTRUCTOR={destructor}", f"-DTHROWING_TRANSFER={transfer}"]
        accepted = subprocess.run([*flags, *modes, path], capture_output=True, text=True, timeout=30)
        assert accepted.returncode == 0, accepted
        for side in ("first", "second"):
            result = subprocess.run([*flags, *modes, f"-DSELECT_{side.upper()}=1", path],
                                    capture_output=True, text=True, timeout=30)
            alternative = f"the {side} alternative of a YCXX Policies variant"
            destructor_cause = f"{alternative} has a destructor that may throw"
            transfer_cause = f"constructing {alternative} from an rvalue may throw"
            if not (destructor or transfer):
                assert result.returncode == 0, result
                continue
            assert result.returncode == 1 and result.stderr.count("error:") == 1, result
            expected = destructor_cause if destructor else transfer_cause
            unexpected = transfer_cause if destructor else destructor_cause
            assert expected in result.stderr and unexpected not in result.stderr, result
