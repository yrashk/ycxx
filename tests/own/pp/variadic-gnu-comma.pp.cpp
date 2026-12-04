// GNU comma elision (docs/EXTENSIONS.md): in `, ## __VA_ARGS__` the `##` pastes nothing. The
// comma goes when the variable arguments are omitted, or empty in a macro whose only parameter
// is `...`; it stays when they are written, even empty. The arguments are not replaced before
// substitution, as an operand of `##` is not ([cpp.subst]/1), so a nested use of the macro stays
// painted ([cpp.rescan]/2). The same holds for a named variadic parameter.
// GCC's ISO modes keep the comma of `H()`; Clang and GCC's gnu++ modes drop it, as ycxx does
// (docs/compatibility.toml, gnu-comma-elision).
// ORACLE: clang
// XFAIL: gcc GCC's ISO modes keep the comma of `H()`
#define ONE 1
#define V(a, ...) v(a, ## __VA_ARGS__)
#define G(a, rest...) g(a, ## rest)
#define H(rest...) h(0, ## rest)
#define K(...) k(0 , ## __VA_ARGS__)
#define M(a, rest...) m(a ## rest, ## rest)
V(1);
V(1,);
V(1, ONE);
V(1, ONE, 2);
V(1, V(2, 3));
G(1);
G(1,);
G(1, ONE, 2);
G(1, G(2));
H();
H(ONE);
K();
K(,);
K(x);
M(x);
M(x, y);
