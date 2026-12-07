"""Build an ordinary C++ consumer of an independent YCXX Policies package."""

import os
import pathlib
import pty
import re
import resource
import select
import shutil
import signal
import subprocess
import sys
import tempfile

from policies_capability_rights import check_capability_rights
from policies_runtime_budget import check_runtime_budget_constraint
from policies_variant_transfer import check_variant_transfer


def check_deleted_constructors(compiler, include, checks):
    deleted = pathlib.Path(__file__).with_name("policies_deleted_constructors.cpp")
    flags = [compiler, "-std=c++20", f"-DYCXX_POLICIES_RUNTIME_CHECKS={int(checks)}",
             "-I", str(include), "-fsyntax-only", str(deleted)]
    subprocess.run([*flags, "-DSHARE_OR_TRANSFER"], check=True, timeout=30)
    rejected = subprocess.run(flags, capture_output=True, text=True, timeout=30)
    assert rejected.returncode == 1, rejected
    expected = {
        "token": ("capabilities.hpp", "token"),
        "owner": ("ownership/runtime.hpp", "runtime_state"),
        "handler": ("effects/handler.hpp", "scoped_handler"),
        "budget": ("effects/runtime.hpp", "budget"),
        "choice": ("ownership/variant.hpp", "variant"),
    }
    cases = [(line, *match.groups()) for line, statement in enumerate(deleted.read_text().splitlines(), 1)
             if (match := re.match(r"void (copy|move)_(\w+)\(", statement))]
    errors = list(re.finditer(rf"^{re.escape(str(deleted))}:(\d+):\d+: error: (.*)$", rejected.stderr, re.M))
    assert len(errors) == len(cases) == 8, rejected
    boundaries = [error.start() for error in errors[1:]] + [len(rejected.stderr)]
    for (line, operation, guard), error, end in zip(cases, errors, boundaries):
        assert int(error[1]) == line and re.search(r"\bdeleted\b", error[2]), rejected
        header, name = expected[guard]
        path = include / "ycxx" / header
        parameter = f"const {name}&" if operation == "copy" else f"{name}&&"
        declaration = f"{name}({parameter}) = delete"
        [declared] = [line for line, text in enumerate(path.read_text().splitlines(), 1) if declaration in text]
        assert f"{path}:{declared}:" in rejected.stderr[error.end():end], rejected


cmake, compiler, source = sys.argv[1:]
with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    vendor = root / "vendor"
    shutil.copytree(source, vendor)

    def configure(source, build, *options):
        subprocess.run([cmake, "-S", str(source), "-B", str(build), "-G", "Ninja",
                        f"-DCMAKE_CXX_COMPILER={compiler}", *options], check=True, timeout=30)

    consumer = root / "consumer"
    consumer.mkdir()
    (consumer / "main.cpp").write_text("""\
#include <ycxx/ownership.hpp>
#include <ycxx/ownership/runtime.hpp>
#include <ycxx/ownership/variant.hpp>
#include <ycxx/capabilities.hpp>
#include <ycxx/effects.hpp>
#include <ycxx/effects/handler.hpp>
#include <ycxx/effects/runtime.hpp>
#include <cstdio>
#include <cwchar>
#include <type_traits>

void inspect(const ycxx::ownership::linear_state& owner) noexcept { owner.observe(); }
using Rule = ycxx::ownership::verified_observes<decltype(&inspect), &inspect>;
using Check = ycxx::ownership::use_policy<Rule>;

namespace caps = ycxx::capabilities;
inline constexpr caps::rights_mask read_right = 1;
inline constexpr caps::rights_mask write_right = 2;

class Store {
  friend int main(int, char**);
  inline static int cells_[2]{17, 22};

  static caps::token<Store, read_right> reader(caps::scope_id scope) noexcept {
    return caps::token<Store, read_right>(scope);
  }
  static caps::token<Store, read_right | write_right> editor(caps::scope_id scope) noexcept {
    return caps::token<Store, read_right | write_right>(scope);
  }

 public:
  template<caps::rights_mask Granted> requires caps::grants<Granted, read_right>
  static int get(const caps::token<Store, Granted>& authority, caps::scope_id scope) noexcept {
    authority.template require<read_right>(scope);
    return cells_[scope - 1];
  }

  template<caps::rights_mask Granted> requires caps::grants<Granted, write_right>
  static void set(const caps::token<Store, Granted>& authority, caps::scope_id scope, int value) noexcept {
    authority.template require<write_right>(scope);
    cells_[scope - 1] = value;
  }
};

template<class T>
concept CanWrite = requires(const T& authority) { Store::set(authority, 1, 28); };
template<class T>
concept CanRead = requires(const T& authority) { Store::get(authority, 1); };

struct OtherStore;
using Reader = caps::token<Store, read_right>;
using Editor = caps::token<Store, read_right | write_right>;
static_assert(!std::is_default_constructible_v<Reader>);
static_assert(!std::is_constructible_v<Reader, caps::scope_id>);
static_assert(!std::is_copy_constructible_v<Reader>);
static_assert(std::is_nothrow_move_constructible_v<Reader>);
static_assert(CanRead<Reader> && !CanWrite<Reader> && CanWrite<Editor>);
static_assert(!CanRead<caps::token<OtherStore, read_right>>);

struct ReadEffect;
namespace fx = ycxx::effects;
using ReadBudget = fx::budget<ReadEffect, 2>;
using ReadOnce = fx::set<fx::at_most<ReadEffect, 1>>;
void spend_again(ReadBudget& budget) noexcept;
static_assert(!std::is_copy_constructible_v<ReadBudget>);
static_assert(!std::is_move_constructible_v<ReadBudget>);
static_assert(!std::is_copy_assignable_v<ReadBudget>);
static_assert(!std::is_move_assignable_v<ReadBudget>);

int read_resource(const Reader& authority, ReadBudget& budget) noexcept {
  budget.spend();
  return Store::get(authority, 1);
}
using ReadPolicy = fx::use_policy<Rule, fx::trusted<decltype(&read_resource), &read_resource, ReadOnce>>;

struct ReadHandler {
  int contents;
  int operator()(int offset) { return contents + offset; }
};
using ReadScope = fx::scoped_handler<ReadEffect, ReadHandler>;
static_assert(!std::is_copy_constructible_v<ReadScope>);
static_assert(!std::is_move_constructible_v<ReadScope>);

int read_in(ReadScope& context, int offset) { return context.perform(offset); }

namespace own = ycxx::ownership;
struct Receipt { own::linear_state state; int value; };
struct Permit { own::affine_state state; int value; };
using Choice = own::variant<Receipt, Permit>;
static_assert(!std::is_copy_constructible_v<Choice>);
static_assert(!std::is_move_constructible_v<Choice>);

int check_choice(bool choose_receipt) {
  Choice choice = choose_receipt ? Choice(own::first_t{}, Receipt{{}, 27})
                                 : Choice(own::second_t{}, Permit{{}, 31});
  if (choice.holds_first()) {
    if (choice.first().value != 27 || choice.holds_second()) return 4;
    Receipt owned = choice.take_first();
    owned.state.consume();
    return choice.holds_first() || choice.holds_second() || owned.value != 27;
  }
  return !choice.holds_second() || choice.second().value != 31;
}

struct Counted {
  int& moves;
  int& drops;
  Counted(int& moves, int& drops) noexcept : moves(moves), drops(drops) {}
  Counted(Counted&& other) noexcept : moves(other.moves), drops(other.drops) { ++moves; }
  ~Counted() noexcept { ++drops; }
};

bool check_variant_move() {
  int moves = 0, drops = 0;
  {
    own::variant<Counted, Permit> choice(own::first_t{}, Counted(moves, drops));
    if (moves != 1 || drops != 1) return false;
    auto result = choice.take_first();
    if (moves != 2 || drops != 2 || choice.holds_first()) return false;
  }
  return drops == 3;
}

int unwind_choice(bool choose_receipt) {
  try {
    Choice choice = choose_receipt ? Choice(own::first_t{}, Receipt{{}, 27})
                                   : Choice(own::second_t{}, Permit{{}, 31});
    throw 17;
  } catch (int value) {
    return value != 17;
  }
}

int main(int argc, char**) {
  if (argc == 10) {
    std::printf("%zu/%zu %zu/%zu %zu/%zu %zu/%zu\\n",
                sizeof(ycxx::ownership::linear_state), alignof(ycxx::ownership::linear_state),
                sizeof(Reader), alignof(Reader), sizeof(ReadBudget), alignof(ReadBudget),
                sizeof(Choice), alignof(Choice));
    return 0;
  }
  ycxx::ownership::linear_state owner;
  auto moved = static_cast<ycxx::ownership::linear_state&&>(owner);
  inspect(moved);
  moved.consume();
  if (argc == 11) moved.consume();
  if (argc == 12) inspect(owner);  // borrow through the moved-from owner
  if (argc == 13) {
    ycxx::ownership::linear_state unconsumed;
    return 0;
  }
  if (argc == 14) {
    [[maybe_unused]] auto transferred = static_cast<ycxx::ownership::linear_state&&>(moved);
    return 0;
  }

  auto reader = Store::reader(1);
  if (argc == 2) return Store::get(reader, 2);  // wrong resource scope
  auto next = static_cast<Reader&&>(reader);
  if (argc == 3) return Store::get(reader, 1);  // moved-from token
  if (argc == 4) {
    next.release();
    return Store::get(next, 1);
  }
  ReadBudget budget;
  if (read_resource(next, budget) != 17 || read_resource(next, budget) != 17) return 1;
  if (argc == 5) {
    if (std::fwide(stderr, 1) <= 0) return 2;  // the report must survive a wide stderr stream
    spend_again(budget);  // exhausted effect budget in a separate translation unit
    return Store::get(next, 1);
  }
  ReadHandler primary{17}, fallback{22};
  ReadScope outer(primary);
  {
    ReadScope inner(fallback);
    if (read_in(inner, 1) != 23) return 2;
  }
  if (read_in(outer, 1) != 18) return 3;
  if (argc == 6) {
    Choice abandoned(own::first_t{}, Receipt{{}, 27});
    return abandoned.first().value != 27;  // a live linear alternative at scope exit
  }
  if (argc == 7) {
    Choice inactive(own::second_t{}, Permit{{}, 31});
    return inactive.first().value;  // wrong active alternative
  }
  if (argc == 8) {
    Choice exhausted(own::first_t{}, Receipt{{}, 27});
    Receipt owned = exhausted.take_first();
    owned.state.consume();
    return exhausted.first().value;  // no alternative after taking ownership
  }
  if (argc == 9) return unwind_choice(true);  // a live linear alternative during unwind
  if (check_choice(true) || check_choice(false) || unwind_choice(false) || !check_variant_move()) return 5;
  auto editor = Store::editor(2);
  Store::set(editor, 2, 28);
  return Store::get(editor, 2) != 28;
}
""")
    (consumer / "budget.cpp").write_text("""\
#include <ycxx/effects/runtime.hpp>

struct ReadEffect;
using ReadBudget = ycxx::effects::budget<ReadEffect, 2>;
void spend_again(ReadBudget& budget) noexcept { budget.spend(); }
""")
    signal_macros = root / "signal-macros.cpp"
    signal_macros.write_text("""\
#include <signal.h>

inline int empty_set(sigset_t* set) { return sigemptyset(set); }
inline int add_signal(sigset_t* set, int signal) { return sigaddset(set, signal); }

// Exercise POSIX implementations that expose these interfaces as macros.
#undef sigemptyset
#undef sigaddset
#define sigemptyset(set) (empty_set(set))
#define sigaddset(set, signal) (add_signal(set, signal))
#include <ycxx/ownership/runtime.hpp>
""")
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    (consumer / "CMakeLists.txt").write_text("""\
cmake_minimum_required(VERSION 3.20)
project(consumer LANGUAGES CXX)
if(VENDORED)
  add_subdirectory(../vendor policies)
else()
  find_package(YCXXPolicies 0.1 CONFIG REQUIRED)
endif()
add_executable(consumer main.cpp budget.cpp)
target_link_libraries(consumer PRIVATE YCXXPolicies::policies)
add_executable(hosted_consumer main.cpp budget.cpp)
target_link_libraries(hosted_consumer PRIVATE YCXXPolicies::hosted_diagnostics)
""")
    budget_args = ("read", "with", "used", "budget")
    observed_spent = b"the resource was moved or consumed"
    observe_help = b"observe the resource before consuming it, or use its new owner after a move"
    consumed_spent = b"a previous move or consumption made this state unavailable"
    consume_help = b"consume the resource only once and use its new owner after a move"
    linear_obligation = b"a linear resource must be consumed exactly once"
    linear_help = b"consume the resource or transfer it to another owner on every path out of the scope"
    cases = (
        (("wrong-scope",), 22, b"capability scope does not match the requested resource",
         b"the token was granted for scope 1 and the operation requested scope 2",
         b"use a capability granted for the requested scope"),
        (("use", "moved"), 17, b"cannot observe a resource that is no longer live", observed_spent, observe_help),
        (("use", "released", "token"), 17, b"cannot observe a resource that is no longer live", observed_spent, observe_help),
        (budget_args, 17, b"effect budget exhausted before the next use", b"this budget allows at most 2 uses",
         b"reduce the number of calls that spend this budget, or raise the limit if the contract permits it"),
        (("drop", "a", "live", "linear", "owner"), 0, b"a live linear resource reached the end of its scope",
         linear_obligation, linear_help),
        (("read", "from", "the", "inactive", "variant", "arm"), None, b"cannot access an inactive variant alternative",
         b"the operation requested the first alternative and the second alternative is active",
         b"check holds_first() or holds_second() before accessing or taking an alternative"),
        (("read", "a", "variant", "after", "taking", "its", "owner"), None,
         b"cannot access a variant after its active value was taken", None,
         b"use the value returned by take_first() or take_second()"),
        (("unwind", "with", "a", "live", "linear", "variant", "arm", "open"), 0,
         b"a live linear resource reached the end of its scope", linear_obligation, linear_help),
        (("again",) * 10, 0, b"cannot consume or transfer a resource that is no longer live", consumed_spent, consume_help),
        (("borrow",) * 11, 0, b"cannot observe a resource that is no longer live", observed_spent, observe_help),
        (("leave",) * 12, 0, b"a live linear resource reached the end of its scope", linear_obligation, linear_help),
        (("transfer",) * 13, 0, b"cannot consume or transfer a resource that is no longer live", consumed_spent, consume_help),
    )

    guard_traps = (-signal.SIGABRT, -signal.SIGILL, -signal.SIGTRAP)

    def terminal_guard(executable, args, env):
        master, terminal = pty.openpty()
        try:
            result = subprocess.run([executable, *args], stderr=terminal, env=env, timeout=10)
            assert result.returncode in guard_traps, result
            output = b""
            while select.select([master], [], [], 0)[0]:
                output += os.read(master, 4096)
            return output.replace(b"\r\n", b"\n")
        finally:
            os.close(master)
            os.close(terminal)

    layout = None
    terminal_env = dict(os.environ, TERM="xterm-256color")
    terminal_env.pop("NO_COLOR", None)
    for checks in (True, False):
        mode = root / ("guarded" if checks else "unguarded")
        settings = () if checks else ("-DYCXX_POLICIES_RUNTIME_CHECKS=OFF",)
        prefix = mode / "install"
        package_build = mode / "package-build"
        configure(vendor, package_build, f"-DCMAKE_INSTALL_PREFIX={prefix}", *settings)
        subprocess.run([cmake, "--install", str(package_build)], check=True, timeout=30)
        relocated = mode / "relocated"
        prefix.rename(relocated)
        check_variant_transfer([compiler, "-std=c++20", f"-DYCXX_POLICIES_RUNTIME_CHECKS={int(checks)}"],
                               relocated / "include", root)
        check_capability_rights([compiler, "-std=c++20", f"-DYCXX_POLICIES_RUNTIME_CHECKS={int(checks)}"],
                                relocated / "include", root)
        check_runtime_budget_constraint([compiler, "-std=c++20", f"-DYCXX_POLICIES_RUNTIME_CHECKS={int(checks)}"],
                                        relocated / "include", root)
        check_deleted_constructors(compiler, relocated / "include", checks)
        if checks:
            subprocess.run([compiler, "-std=c++20", "-DYCXX_POLICIES_HOSTED_DIAGNOSTICS=1",
                            "-I", relocated / "include", "-fsyntax-only", signal_macros], check=True, timeout=30)

        consumers = (
            ("installed", (f"-DCMAKE_PREFIX_PATH={relocated}",)),
            ("vendored", ("-DVENDORED=ON", *settings)),
        )
        for name, options in consumers:
            build = mode / name
            configure(consumer, build, *options)
            subprocess.run([cmake, "--build", str(build)], check=True, timeout=30)
            for hosted, target in ((False, "consumer"), (True, "hosted_consumer")):
                executable = str(build / target)
                success = subprocess.run([executable], check=True, capture_output=True, timeout=10)
                assert not success.stderr, success
                current_layout = subprocess.check_output([executable, *(["abi"] * 9)], timeout=10)
                if layout is None:
                    layout = current_layout
                assert current_layout == layout, (name, mode, current_layout, layout)
                for args, unguarded_result, headline, detail, help_text in cases:
                    if not checks and unguarded_result is None:
                        continue  # The guarded variant tests would access inactive storage.
                    result = subprocess.run([executable, *args], capture_output=True, timeout=10)
                    if checks and hosted:
                        assert result.returncode in guard_traps and not result.stdout, result
                        report = [b"ycxx policies: error: " + headline]
                        if detail:
                            report.append(b"note: " + detail)
                        report.append(b"help: " + help_text)
                        assert result.stderr == b"\n".join(report) + b"\n", (args, result)
                        if name == "installed":
                            colored = terminal_guard(executable, args, terminal_env)
                            colored_report = (result.stderr
                                              .replace(b"ycxx policies: error:", b"ycxx policies: \x1b[1;31merror\x1b[0m:")
                                              .replace(b"\nnote:", b"\n\x1b[1;36mnote\x1b[0m:")
                                              .replace(b"\nhelp:", b"\n\x1b[1;32mhelp\x1b[0m:"))
                            assert colored == colored_report, (args, colored, colored_report)
                    elif checks:
                        assert result.returncode in guard_traps and not result.stderr and not result.stdout, (args, result)
                    else:
                        assert result.returncode == unguarded_result and not result.stderr and not result.stdout, (args, result)
                if checks and hosted and name == "installed":
                    reader, writer = os.pipe()
                    os.close(reader)
                    with os.fdopen(writer, "wb") as closed_pipe:
                        broken = subprocess.run([executable, *budget_args], stderr=closed_pipe, timeout=10)
                    assert broken.returncode in guard_traps, broken
                    for setting in ({"NO_COLOR": "1"}, {"TERM": "dumb"}):
                        plain = terminal_guard(executable, budget_args, {**terminal_env, **setting})
                        assert b"error: effect budget exhausted" in plain and b"\x1b" not in plain, plain
