"""Check active owner alternatives with the portable and checked package."""

import os
import pathlib
import platform
import resource
import signal
import subprocess
import sys
import tempfile

from policies_capability_rights import check_capability_rights
from policies_runtime_budget import check_runtime_budget_constraint
from policies_variant_transfer import check_variant_transfer

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "daemon"))
from runtime_dir import runtime_root


ycxx, host, include = sys.argv[1:]
base = pathlib.Path(__file__).with_suffix(".cpp").read_text()
selection = "using Choice = own::variant<Receipt, Permit>;"
activation = "using VariantPolicy = own::use_policy<own::tracks_variant<Choice>>;"
source = base.replace(selection, f"{selection}\n{activation}")
flags = [ycxx, "cxx", "--no-daemon", "-fcheck-policies", "-fsyntax-only", "-I", include]


native_body = """\
int main(int argc, char**) {
  if (argc != 2) {
    auto issued = issue_receipt();
    Choice initial(own::first_t{}, static_cast<Receipt&&>(issued));
    Choice selected(own::first_t{}, initial.take_first());
    if (initial.holds_first() || !selected.holds_first()) return 2;
    const auto& view = selected.first();
    const auto& alias = view;
    read(alias);
    auto receipt = selected.take_first();
    close(static_cast<Receipt&&>(receipt));
    return selected.holds_first();
  }
  Choice selected(own::second_t{}, issue_permit());
  if (selected.holds_first()) return 3;
  const auto& view = selected.second();
  const auto& alias = view;
  read_permit(alias);
  return 0;
}
"""

def check(name, text, error=None, other_sources=(), options=()):
    path = root / f"{name}.cpp"
    path.write_text(text)
    result = subprocess.run([*flags, *options, str(path), *map(str, other_sources)],
                            capture_output=True, text=True, timeout=90)
    if error is None:
        assert result.returncode == 0, result.stderr
    else:
        assert result.returncode == 1 and error in result.stderr, result.stderr
    return result.stderr


with tempfile.TemporaryDirectory(prefix="ycxx-variant-flow-") as tmp:
    root = pathlib.Path(tmp)
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    choices = ((), ("affine",))
    trap_signals = (-signal.SIGABRT, -signal.SIGILL, -signal.SIGTRAP)
    for runtime_checks in (0, 1):
        check_variant_transfer([ycxx, "cxx", "--no-daemon", f"-DYCXX_POLICIES_RUNTIME_CHECKS={runtime_checks}"], include, root)
        freestanding = [ycxx, "cxx", "--no-daemon", "--target=x86_64-linux-gnu", "-ffreestanding",
                        f"-DYCXX_POLICIES_RUNTIME_CHECKS={runtime_checks}"]
        check_capability_rights(freestanding, include, root)
        check_runtime_budget_constraint(freestanding, include, root)
    check("chosen", source)
    capability = pathlib.Path(__file__).with_name("policies_variant_capability.cpp").read_text()
    check("capability", capability)
    check("capability_grade_exceeded", capability.replace("fx::at_most<Read, 2>", "fx::at_most<Read, 1>"),
          "contract allows at most 1 use of effect")

    chosen = root / "chosen.cpp"
    guarded = root / "capability.cpp"
    for program in (chosen, guarded):
        portable = root / f"{program.stem}-portable"
        subprocess.run([host, "-std=c++20", "-I", include, program, "-o", portable],
                       check=True, timeout=90)
        for args in choices:
            subprocess.run([portable, *args], check=True, timeout=10)
    result = subprocess.run([root / "capability-portable", "affine", "wrong-scope"], timeout=10)
    assert result.returncode in trap_signals
    check("direct_operations", source.replace(
        "    const auto& view = choice.first();\n    read(view);", "    read(choice.first());").replace(
        "    auto receipt = choice.take_first();\n    close(static_cast<Receipt&&>(receipt));",
        "    close(choice.take_first());"))
    check("reflected", source.replace(activation, """
struct Selection { using Policy = own::use_policy<own::tracks_variant<Choice>>; };
struct [[=Selection::Policy{}]] Reflected {};
"""))
    rules = root / "variant_rules.cpp"
    declarations = """\
#include <ycxx/ownership.hpp>
#include <ycxx/ownership/variant.hpp>
namespace own = ycxx::ownership;
class Receipt;
class Permit;
using Choice = own::variant<Receipt, Permit>;
"""
    permit_mode = "using PermitMode = own::use_policy<own::affine<Permit>>;\n"
    rules_source = declarations + permit_mode + activation + "\n"
    caller_source = base.replace("own::linear<Receipt>, own::affine<Permit>,", "own::linear<Receipt>,")
    rules.write_text(rules_source)
    check("composed_registry", caller_source, other_sources=(rules,))
    with tempfile.TemporaryDirectory(prefix="ycv-", dir=runtime_root("ycv-")) as sockets:
        env = {k: v for k, v in os.environ.items() if k not in ("YCXX_DAEMON", "YCXX_NO_DAEMON")}
        env.update(YCXX_RUNTIME_DIR=sockets, YCXX_ROOT=str(root), YCXX_THREADS="2")
        resident_flags = ["--daemon=require" if flag == "--no-daemon" else flag for flag in flags]
        caller = root / "composed_registry.cpp"

        def resident():
            return subprocess.run([*resident_flags, str(caller), str(rules)], cwd=root, env=env,
                                  capture_output=True, text=True, timeout=90)

        try:
            initial = resident()
            assert initial.returncode == 0, initial.stderr
            rules.write_text(declarations + permit_mode)
            removed = resident()
            expected = check("composed_registry", caller_source, "outside the checked protocol", other_sources=(rules,))
            assert removed.returncode == 1 and removed.stderr == expected, (removed.stderr, expected)
            rules.write_text(rules_source.replace("own::affine<Permit>", "own::linear<Permit>"))
            strict = resident()
            expected = check("composed_registry", caller_source, "owner variant 'choice' may leave its scope",
                             other_sources=(rules,))
            assert strict.returncode == 1 and strict.stderr == expected, (strict.stderr, expected)
            rules.write_text(rules_source)
            restored = resident()
            assert restored.returncode == 0, restored.stderr
        finally:
            subprocess.run([ycxx, "ctl", "shutdown"], cwd=root, env=env, capture_output=True, timeout=10)
    check("missing_registration", base, "outside the checked protocol")
    missing_move = check("missing_move_authorization", source.replace("own::move_transfers<Receipt>, ", ""),
                         "a tracked variant requires move-transfer contracts for both alternatives")
    assert "alternative 'Receipt' has no move-transfer contract" in missing_move, missing_move
    assert "help: declare move transfer" in missing_move, missing_move
    missing_owner = check("missing_owner", source.replace(" own::affine<Permit>,", ""),
                          "a tracked variant requires two unqualified registered owners")
    assert "alternative 'Permit' has no active ownership declaration" in missing_owner, missing_owner
    qualified_owner = check("qualified_owner", declarations.replace(selection,
        "using Choice = own::variant<const Receipt, Permit>;") + """
        using Owners = own::use_policy<own::linear<Receipt>, own::affine<Permit>>;
        """ + activation, "a tracked variant requires two unqualified registered owners")
    assert "note: alternative 'const Receipt' is cv-qualified" in qualified_owner, qualified_owner
    assert "help: use unqualified alternatives with active affine or linear declarations" in qualified_owner, qualified_owner
    wrong_side = check("wrong_side", source.replace("choice.first()", "choice.second()").replace(
        "    read(view);", "    read_permit(view);"),
        "'second()' requires the second alternative 'Permit' to be active in owner variant 'choice'")
    assert "the first alternative 'Receipt' may be active on this path" in wrong_side, wrong_side
    assert "help: guard this use with 'holds_second()'" in wrong_side, wrong_side
    taken = check("taken", source.replace("    close(static_cast<Receipt&&>(receipt));",
          "    close(static_cast<Receipt&&>(receipt));\n    auto again = choice.take_first();"),
        "'take_first()' requires the first alternative 'Receipt' to be active in owner variant 'choice'")
    assert "note: the active alternative may already have been taken here" in taken, taken
    assert "help: take the active value at most once" in taken, taken
    check("borrowed", source.replace("    read(view);\n", "").replace(
        "    auto receipt = choice.take_first();", "    auto receipt = choice.take_first();\n    read(view);"),
          "owner variant 'choice' may still have a live shared borrow 'view'")
    check("reborrowed", source.replace("    read(view);\n", "    const auto& alias = view;\n").replace(
        "    auto receipt = choice.take_first();", "    auto receipt = choice.take_first();\n    read(alias);"),
          "owner variant 'choice' may still have a live shared borrow 'alias'")
    check("linear_alternative", source.replace("    auto receipt = choice.take_first();\n"
          "    close(static_cast<Receipt&&>(receipt));", "    return 0;"),
          "owner variant 'choice' may leave its scope")
    check("throwing", "void potentially_throwing();\n" + source.replace("    read(view);",
          "    read(view);\n    potentially_throwing();"),
          "this operation can throw while a linear alternative of owner variant 'choice' is still live")
    check("escaped", source.replace("  if (choice.holds_first())", "  auto* escaped = &choice;\n"
          "  if (choice.holds_first())"),
          "resource aliases are outside the checked protocol")
    check("bad_type", source.replace("own::tracks_variant<Choice>", "own::tracks_variant<Receipt>"),
          "a tracked variant must name an unqualified ycxx::ownership::variant specialization")
    conflicting = check("conflict", source.replace(activation,
        "using Direct = own::use_policy<own::linear<Choice>>;\n" + activation),
        "a tracked variant cannot also have a direct ownership mode")
    assert "note: this declaration marks the whole variant as linear" in conflicting, conflicting
    check("aggregate", source.split("int handle(", 1)[0] + """\
struct Stage { Choice choice; };

int main() {
  Stage stages[2]{{Choice(own::first_t{}, issue_receipt())},
                  {Choice(own::second_t{}, issue_permit())}};
  {
    const auto& shared = stages[1].choice.second();
    read_permit(shared);
    auto receipt = stages[0].choice.take_first();
    close(static_cast<Receipt&&>(receipt));
  }
  return stages[0].choice.holds_first();
}
""")

    direct = root / "native.cpp"
    native_text = source.split("int handle(", 1)[0] + native_body
    direct.write_text(native_text)
    check("moved_into_variant", native_text.replace("    Choice selected", "    read(issued);\n    Choice selected"),
          "linear resource 'issued' may already have transferred its obligation")
    leak_text = native_text.replace("    auto receipt =", "    if (argc > 2) return 0;\n    auto receipt =")
    leak = root / "native_leak.cpp"
    leak.write_text(leak_text)
    variants = [ycxx, "cxx", "--no-daemon", "-I", include]
    darwin = [*variants, "--target=arm64-apple-darwin"]
    programs = (direct, chosen, guarded, root / "reflected.cpp")
    # PARITY: by design: execute each binary only on its native host and ISA.
    mac_host = sys.platform == "darwin" and platform.machine() in ("arm64", "aarch64")
    targets = [(darwin, bytes.fromhex("cffaedfe"), mac_host)]
    if sys.platform == "linux" and platform.machine() in ("x86_64", "amd64"):
        linux = [*variants, "--target=x86_64-linux-gnu", "-nostdlib"]
        targets.append((linux, b"\x7fELF", True))
    for checks in (1, 0):
        mode = f"-DYCXX_POLICIES_RUNTIME_CHECKS={checks}"
        check("native_leak", leak_text, "owner variant 'selected' may leave its scope", options=(mode,))
        expected_violation = trap_signals if checks else (0,)
        for target, magic, native_host in targets:
            for program in programs:
                executable = root / program.stem
                subprocess.run([*target, mode, "-fcheck-policies", program, "-o", executable],
                               check=True, timeout=90)
                assert executable.read_bytes()[:4] == magic
                if native_host:
                    for args in choices:
                        subprocess.run([executable, *args], check=True, timeout=10)
            if native_host:
                bad_scope = subprocess.run([root / guarded.stem, "affine", "wrong-scope"], timeout=10)
                assert bad_scope.returncode in expected_violation, bad_scope
                unchecked = root / "unchecked-leak"
                subprocess.run([*target, mode, leak, "-o", unchecked], check=True, timeout=90)
                result = subprocess.run([unchecked, "strict", "leak"], timeout=10)
                assert result.returncode in expected_violation, result
