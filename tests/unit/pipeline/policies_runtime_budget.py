"""Compile the standalone runtime budget constraint with one toolchain."""

import subprocess


SOURCE = """\
#include <ycxx/effects.hpp>
#include <ycxx/effects/runtime.hpp>

namespace fx = ycxx::effects;
struct Send;
using NoSends = fx::set<>;

template<unsigned long long Maximum>
concept CanNameRuntimeBudget = requires { typename fx::budget<Send, Maximum>; };

static_assert(CanNameRuntimeBudget<1>);
static_assert(!CanNameRuntimeBudget<0>);
fx::budget<Send, REQUESTED_MAXIMUM> quota;
"""


def check_runtime_budget_constraint(compiler, include, directory):
    source = directory / "runtime-budget-maximum.cpp"
    source.write_text(SOURCE)
    flags = [*compiler, "-I", str(include), "-fsyntax-only"]

    accepted = subprocess.run([*flags, "-DREQUESTED_MAXIMUM=1", source],
                              capture_output=True, text=True, timeout=30)
    assert accepted.returncode == 0 and not accepted.stderr, accepted

    rejected = subprocess.run([*flags, "-DREQUESTED_MAXIMUM=0", source],
                              capture_output=True, text=True, timeout=30)
    assert rejected.returncode == 1 and "error:" in rejected.stderr, rejected
    assert "Maximum > 0" in rejected.stderr and "Maximum = 0" in rejected.stderr, rejected
