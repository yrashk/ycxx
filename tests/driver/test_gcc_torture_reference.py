"""Synthetic contracts for the authenticated GCC torture reference pilot."""

import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from tests.driver import gcc_torture_reference as adapter
from tests.driver.transcript import Run


EXECUTE = "gcc/testsuite/gcc.c-torture/execute"
SCREENED = "int main(void){return 0;}\n"
PIN = {"revision": "synthetic-revision", "sha256": "a" * 64, "inventory_sha256": "b" * 64}


def digest(text):
    return hashlib.sha256(text.encode()).hexdigest()


def write_fixture(root, path, text):
    source = root / path
    source.parent.mkdir(parents=True, exist_ok=True)
    source.write_bytes(text.encode())
    return digest(text)


class InventoryContract(unittest.TestCase):
    @patch.object(adapter, "observe", return_value={"verdict": "pass", "stages": {}})
    def test_fixed_reviewed_hash_dispatch_and_distinct_inventories(self, observe):
        approved = f"{EXECUTE}/reviewed.c"
        changed = f"{EXECUTE}/reviewed-other.c"
        metadata = f"{EXECUTE}/with-metadata.c"
        outside = f"{EXECUTE}/screened-outside.c"
        not_screened = f"{EXECUTE}/not-screened.c"
        nested = (f"{EXECUTE}/ieee/nested.c", f"{EXECUTE}/builtins/fixture.h")
        support = (f"{EXECUTE}/execute.exp", f"{EXECUTE}/fixture.h")
        unopened = "gcc/testsuite/gcc.dg/not-in-the-execute-suite.c"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources = {
                approved: SCREENED,
                changed: "// later authenticated source\n" + SCREENED,
                metadata: "/* { dg-do run } */\n" + SCREENED,
                outside: SCREENED,
                not_screened: "long ordinary_data;\n",
                nested[0]: SCREENED,
                nested[1]: "/* synthetic nested support */\n",
                support[0]: "# synthetic harness data\n",
                support[1]: "/* synthetic direct support */\n",
                "COPYING": "synthetic license record\n",
                "COPYING3": "second synthetic license record\n",
            }
            verified = {path: write_fixture(root, path, text) for path, text in sources.items()}
            verified[unopened] = digest("absent out-of-scope source")
            self.assertFalse((root / unopened).exists())
            compilers = {"gcc": "/synthetic/pinned/gcc", "clang": "/synthetic/pinned/clang"}

            pilot = {Path(approved).name: verified[approved], Path(changed).name: digest(SCREENED)}
            with patch.object(adapter, "PILOT_SOURCES", pilot):
                report = adapter.run(root, PIN, verified, compilers=compilers, timeout=7)

            self.assertEqual(report["revision"], PIN["revision"])
            self.assertEqual(report["archive_sha256"], PIN["sha256"])
            self.assertEqual(report["inventory_sha256"], PIN["inventory_sha256"])
            self.assertEqual(report["direct_case_count"], 5)
            self.assertEqual(report["selected_count"], 1)
            self.assertEqual(report["reference_totals"],
                             {name: {"pass": 1} for name in compilers})
            cases = {row["path"]: row for row in report["direct_cases"]}
            deferrals = {
                changed: "reviewed-pilot-source-differs",
                metadata: "upstream-dejagnu-metadata",
                outside: "outside-bounded-reference-pilot",
                not_screened: "outside-initial-source-screen",
            }
            self.assertEqual(set(cases), {approved, *deferrals})
            self.assertEqual(report["deferral_totals"], dict.fromkeys(deferrals.values(), 1))
            self.assertEqual(cases[metadata]["dg_directives"], ["dg-do"])
            for path, reason in deferrals.items():
                self.assertEqual(cases[path]["deferred"], reason)
                self.assertNotIn("reference", cases[path])
            self.assertEqual(cases[approved]["reference"],
                             {name: {"verdict": "pass", "stages": {}} for name in compilers})
            for path in cases:
                self.assertEqual(cases[path]["sha256"], verified[path])
            for key, paths, reason in (
                ("nested_inventory", nested, "separate-nested-harness-or-support"),
                ("support_inventory", support, "top-level-harness-or-support"),
            ):
                rows = {item["path"]: item for item in report[key]}
                self.assertEqual(set(rows), set(paths))
                for path in paths:
                    self.assertEqual(rows[path], {"path": path, "sha256": verified[path],
                                                  "reason": reason})

            self.assertEqual(observe.call_count, len(compilers))
            for compiler in compilers.values():
                observe.assert_any_call(root / approved, compiler, 7)
            for path, text in sources.items():
                self.assertEqual((root / path).read_bytes(), text.encode())

    def test_verification_blocks_stale_source_before_each_dispatch(self):
        approved = f"{EXECUTE}/a-reviewed.c"
        later = f"{EXECUTE}/z-later-direct.c"
        compilers = {"gcc": "/synthetic/pinned/gcc", "clang": "/synthetic/pinned/clang"}
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources = {
                approved: SCREENED,
                later: SCREENED,
                f"{EXECUTE}/execute.exp": "# synthetic harness data\n",
                "COPYING": "synthetic license record\n",
                "COPYING3": "second synthetic license record\n",
            }
            verified = {path: write_fixture(root, path, text) for path, text in sources.items()}

            def change_approved(source, _compiler, _timeout):
                self.assertEqual(source, root / approved)
                write_fixture(root, approved, "// changed after first dispatch\n" + SCREENED)
                return {"verdict": "pass", "stages": {}}

            pilot = {Path(approved).name: verified[approved]}
            with patch.object(adapter, "PILOT_SOURCES", pilot):
                write_fixture(root, later, "// changed before verification\n" + SCREENED)
                with patch.object(adapter, "observe") as observe:
                    with self.assertRaises(ValueError):
                        adapter.run(root, PIN, verified, compilers=compilers)
                observe.assert_not_called()

                write_fixture(root, later, SCREENED)
                with patch.object(adapter, "observe", side_effect=change_approved) as observe:
                    with self.assertRaises(ValueError):
                        adapter.run(root, PIN, verified, compilers=compilers)
                observe.assert_called_once()


class ObservationContract(unittest.TestCase):
    def test_compile_link_run_and_stopping_verdicts(self):
        compiler = "/synthetic/pinned/gcc"
        cases = (
            ((0, 0, 0), "pass", None),
            ((1,), "compile-fail", None),
            ((0, 2), "link-fail", None),
            ((0, 0, 9), "run-fail", None),
            ((None,), "timeout", "compile"),
            ((0, None), "timeout", "link"),
            ((0, 0, None), "timeout", "run"),
        )
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            filename = "input with spaces.c"
            expected_sha = write_fixture(root, filename, SCREENED)
            source = root / filename
            for statuses, verdict, timeout_stage in cases:
                with self.subTest(statuses=statuses):
                    observations = iter(statuses)
                    private_dirs = []

                    combined = b"" if timeout_stage else b"out\x00\xff\r\n"

                    def record(_transcript, stage, argv, *, cwd, timeout, **options):
                        self.assertEqual(timeout, 7)
                        self.assertTrue(Path(cwd).is_dir())
                        self.assertNotEqual(Path(cwd), root)
                        private_dirs.append(Path(cwd))
                        if stage == "run":
                            self.assertEqual(options, {"env": {"LC_ALL": "C"}, "combined_limit": 65536})
                            return Run(next(observations), "", "", 0.0, combined=combined)
                        self.assertEqual(options, {})
                        return Run(next(observations), f"{stage} output", f"{stage} diagnostics", 0.0)

                    with patch.object(adapter.Transcript, "run", autospec=True,
                                      side_effect=record) as launch:
                        observed = adapter.observe(source, compiler, timeout=7)
                    self.assertEqual(observed["verdict"], verdict)
                    if timeout_stage is not None:
                        self.assertEqual(observed["stage"], timeout_stage)
                    self.assertEqual(launch.call_count, len(statuses))
                    stages = ("compile", "link", "run")[:len(statuses)]
                    self.assertEqual(tuple(observed["stages"]), stages)
                    self.assertEqual(len(set(private_dirs)), 1)
                    self.assertEqual(tuple(call.args[1] for call in launch.call_args_list), stages)
                    argv = [list(call.args[2]) for call in launch.call_args_list]
                    object_path = str(private_dirs[0] / "case.o")
                    executable = str(private_dirs[0] / "case")
                    self.assertEqual(argv[0],
                                     [compiler, "-std=c23", "-pedantic-errors", "-O0",
                                      "-c", str(source), "-o", object_path])
                    if len(argv) > 1:
                        self.assertEqual(argv[1], [compiler, object_path, "-o", executable])
                    if len(argv) > 2:
                        self.assertEqual(argv[2], [executable])
                    for stage, command, status in zip(stages, argv, statuses):
                        expected = {"argv": command, "exit": status}
                        if stage == "run":
                            expected["combined_hex"] = combined.hex()
                        else:
                            expected.update(stdout=f"{stage} output", stderr=f"{stage} diagnostics")
                        self.assertEqual(observed["stages"][stage], expected)
            self.assertEqual(hashlib.sha256(source.read_bytes()).hexdigest(), expected_sha)

    @patch.object(adapter, "Transcript", autospec=True)
    def test_split_output_failures_stop_before_the_next_stage(self, transcript):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_fixture(root, "input.c", SCREENED)
            for stage in ("compile", "link"):
                prior = [Run(0, "", "", 0.0)] if stage == "link" else []
                for status in (0, 1):
                    for verdict, failure in (("output-limit", {"output_limit": True}),
                                             ("lifecycle-error", {"lifecycle_error": True})):
                        with self.subTest(stage=stage, status=status, verdict=verdict):
                            observed = Run(status, "prefix", "diagnostics", 0.0, **failure)
                            transcript.return_value.run.side_effect = [*prior, observed]
                            result = adapter.observe(root / "input.c", "/synthetic/pinned/gcc", timeout=7)
                            self.assertGreater(transcript.call_args.kwargs["split_limit"], 0)
                            self.assertEqual(result["verdict"], verdict)
                            self.assertEqual(tuple(result["stages"]), ("compile", "link")[:len(prior) + 1])
                            record = result["stages"][stage]
                            self.assertEqual(record["exit"], status)
                            self.assertEqual(record["stdout"], observed.stdout)
                            self.assertEqual(record["stderr"], observed.stderr)

    @patch.object(adapter.Transcript, "run", autospec=True)
    def test_combined_limit_precedes_program_exit(self, launch):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "input.c"
            source.write_text(SCREENED)
            for size, status, verdict in (
                (65536, 0, "pass"),
                (65536, 9, "run-fail"),
                (65537, 0, "output-limit"),
                (65537, -9, "output-limit"),
            ):
                with self.subTest(size=size, status=status):
                    data = b"\xff" * size
                    launch.side_effect = [
                        Run(0, "", "", 0.0),
                        Run(0, "", "", 0.0),
                        Run(status, "", "", 0.0, combined=data),
                    ]
                    observed = adapter.observe(source, "/synthetic/pinned/gcc", timeout=7)
                    self.assertEqual(observed["verdict"], verdict)
                    self.assertEqual(observed["stages"]["run"]["exit"], status)
                    self.assertEqual(observed["stages"]["run"]["combined_hex"], data.hex())

    @patch.object(adapter.Transcript, "run", autospec=True)
    def test_lifecycle_error_preserves_zero_exit_and_combined_bytes(self, launch):
        data = b"ok\r\n\x00\xff"
        launch.side_effect = [
            Run(0, "", "", 0.0),
            Run(0, "", "", 0.0),
            Run(0, "", "", 0.0, combined=data, lifecycle_error=True),
        ]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_fixture(root, "input.c", SCREENED)
            observed = adapter.observe(root / "input.c", "/synthetic/pinned/gcc", timeout=7)
        self.assertEqual(observed["verdict"], "lifecycle-error")
        self.assertEqual(observed["stages"]["run"]["exit"], 0)
        self.assertEqual(observed["stages"]["run"]["combined_hex"], data.hex())

    @patch.object(adapter.Transcript, "run", autospec=True)
    def test_missing_pinned_compiler_never_launches(self, launch):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            write_fixture(root, "input.c", SCREENED)
            observed = adapter.observe(root / "input.c", None, timeout=7)
        self.assertEqual(observed["verdict"], "tool-unavailable")
        self.assertFalse(observed["stages"])
        launch.assert_not_called()


if __name__ == "__main__":
    unittest.main()
