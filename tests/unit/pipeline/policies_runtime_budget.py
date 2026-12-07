"""Compile the portable runtime budget and static effect bound constraints."""

import subprocess


RUNTIME_BUDGET = """\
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

STATIC_EFFECT_BOUND = """\
#include <ycxx/effects.hpp>

namespace fx = ycxx::effects;
struct Send;
using LimitedSend = fx::set<fx::at_most<Send, REQUESTED_MAXIMUM>>;
using NoSends = fx::set<>;
"""


def check_runtime_budget_constraint(compiler, include, directory):
    _check_positive_maximum(compiler, include, directory / "runtime-budget-maximum.cpp", RUNTIME_BUDGET)


def check_static_effect_bound(compiler, include, directory):
    _check_positive_maximum(compiler, include, directory / "static-effect-maximum.cpp", STATIC_EFFECT_BOUND)


def _check_positive_maximum(compiler, include, source, program):
    source.write_text(program)
    flags = [*compiler, "-I", str(include), "-fsyntax-only"]

    accepted = subprocess.run([*flags, "-DREQUESTED_MAXIMUM=1", source],
                              capture_output=True, text=True, timeout=30)
    assert accepted.returncode == 0 and not accepted.stderr, accepted

    rejected = subprocess.run([*flags, "-DREQUESTED_MAXIMUM=0", source],
                              capture_output=True, text=True, timeout=30)
    assert rejected.returncode == 1 and "error:" in rejected.stderr, rejected
    assert "Maximum > 0" in rejected.stderr and "Maximum = 0" in rejected.stderr, rejected
