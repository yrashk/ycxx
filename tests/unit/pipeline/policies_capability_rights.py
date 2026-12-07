"""Verify the standalone capability constraints with one compiler."""

from pathlib import Path
import subprocess


MEMBER_PROBE = """\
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

CONSUMER_PROBE = """\
#include <ycxx/capabilities.hpp>

namespace caps = ycxx::capabilities;
template<caps::rights_mask Required> requires caps::grants<1, Required>
void publish() {}
void check() { publish<REQUESTED_RIGHTS>(); }
"""


def check_capability_rights(compiler, include, directory):
    flags = [*compiler, "-I", str(include), "-fsyntax-only"]
    header = (Path(include) / "ycxx" / "capabilities.hpp").read_text().splitlines()
    rejected_rights = ((2, "missing_requested_rights(Granted, Required) == 0"),
                       (3, "missing_requested_rights(Granted, Required) == 0"), (0, "Required != 0"))
    for name, source in (("capability-rights.cpp", MEMBER_PROBE),
                         ("capability-consumer-grants.cpp", CONSUMER_PROBE)):
        path = directory / name
        path.write_text(source)
        accepted = subprocess.run([*flags, "-DREQUESTED_RIGHTS=1", path], capture_output=True, text=True, timeout=30)
        assert accepted.returncode == 0, accepted
        for rights, cause in rejected_rights:
            [line] = [line for line, text in enumerate(header, 1) if cause in text]
            rejected = subprocess.run([*flags, f"-DREQUESTED_RIGHTS={rights}", path],
                                      capture_output=True, text=True, timeout=30)
            assert rejected.returncode == 1 and cause in rejected.stderr, rejected
            assert f"capabilities.hpp:{line}:" in rejected.stderr, rejected
