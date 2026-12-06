"""Compile the portable variant transfer contract with one toolchain."""

import subprocess


PROBE = """\
#include <ycxx/ownership/variant.hpp>

namespace ownership = ycxx::ownership;
struct RiskyAlternative {
  RiskyAlternative() = default;
#if THROWING_DESTRUCTOR
  RiskyAlternative(RiskyAlternative&&) noexcept = default;
  ~RiskyAlternative() noexcept(false) {}
#else
  RiskyAlternative(RiskyAlternative&&) noexcept(false) {}
#endif
};

void select() {
#if SELECT_FIRST
  RiskyAlternative value;
  ownership::variant<RiskyAlternative, int> choice(ownership::first_t{}, static_cast<RiskyAlternative&&>(value));
#elif SELECT_SECOND
  RiskyAlternative value;
  ownership::variant<int, RiskyAlternative> choice(ownership::second_t{}, static_cast<RiskyAlternative&&>(value));
#else
  ownership::variant<int, RiskyAlternative> first(ownership::first_t{}, 1);
  ownership::variant<RiskyAlternative, int> second(ownership::second_t{}, 2);
#endif
}
"""


def check_variant_transfer(compiler, include, directory):
    path = directory / "variant-transfer.cpp"
    path.write_text(PROBE)
    flags = [*compiler, "-I", str(include), "-fsyntax-only"]
    for throwing_destructor in (0, 1):
        mode = f"-DTHROWING_DESTRUCTOR={throwing_destructor}"
        accepted = subprocess.run([*flags, mode, path], capture_output=True, text=True, timeout=30)
        assert accepted.returncode == 0, accepted
        for side in ("first", "second"):
            result = subprocess.run([*flags, mode, f"-DSELECT_{side.upper()}=1", path],
                                    capture_output=True, text=True, timeout=30)
            explanation = (f"the {side} alternative of a YCXX Policies variant must support "
                           "non-throwing construction from an rvalue and destruction")
            assert result.returncode == 1 and explanation in result.stderr, result
