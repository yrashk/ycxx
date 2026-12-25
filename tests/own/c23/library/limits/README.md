# C23 integer limits on native Linux targets

The acceptance case adapts the independent fixture from `c9dfa73c7` for
both Linux LP64 targets. It checks width and range macros in preprocessing
conditions. It permits either plain character signedness and requires only
the language minimum for `MB_LEN_MAX`.

The C execution case checks widths before a second inclusion of `<limits.h>`
and uses the macros in ordinary expressions afterward. It compares widths
with object sizes on these targets, checks signed ranges and exercises
integer promotion and unsigned wraparound. The C++ control uses the common
integer limit macros after repeated inclusion.

| Requirement | N3096 | N3220 |
| --- | --- | --- |
| Integer limits and widths | §5.2.4.2.1 ¶¶1–4 | §5.2.5.3.2 ¶¶1–4 |
| Repeated inclusion | §7.1.2 | §7.1.2 |
| Header definitions | §7.10 ¶¶1, 3 | §7.10 ¶¶1, 3 |

The C fixtures use `REQUIRES: linux` for Linux x86-64 and AArch64. The
C++ control also applies on macOS arm64. None selects a compatibility
profile. The expectations are the same in `spec`, `gcc` and `clang`.
The cases leave `BITINT_MAXWIDTH`, `__STDC_VERSION_LIMITS_H__`, exact
macro expression types and POSIX extensions to separate coverage.
