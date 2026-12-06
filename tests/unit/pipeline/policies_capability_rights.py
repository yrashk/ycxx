"""Verify the standalone capability constraints with one compiler."""

import subprocess


PROBE = """\
#include <ycxx/capabilities.hpp>

namespace caps = ycxx::capabilities;
struct Store;
using Reader = caps::token<Store, 1>;
using Editor = caps::token<Store, 3>;

template<class Token, caps::rights_mask Required>
concept CanRequire = requires(const Token& token) { token.template require<Required>(1); };

static_assert(CanRequire<Reader, 1> && !CanRequire<Reader, 2> && !CanRequire<Reader, 0>);
static_assert(CanRequire<Editor, 3>);

void check(const Reader& token) { token.require<REQUESTED_RIGHTS>(1); }
"""


def check_capability_rights(compiler, include, directory):
    path = directory / "capability-rights.cpp"
    path.write_text(PROBE)
    flags = [*compiler, "-I", str(include), "-fsyntax-only"]
    accepted = subprocess.run([*flags, "-DREQUESTED_RIGHTS=1", path], capture_output=True, text=True, timeout=30)
    assert accepted.returncode == 0, accepted

    for rights, cause in ((2, "missing_requested_rights"), (3, "missing_requested_rights"), (0, "Required != 0")):
        rejected = subprocess.run([*flags, f"-DREQUESTED_RIGHTS={rights}", path],
                                  capture_output=True, text=True, timeout=30)
        assert rejected.returncode == 1 and cause in rejected.stderr, rejected
