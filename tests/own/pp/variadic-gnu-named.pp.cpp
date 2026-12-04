// GNU named variadic parameters (docs/EXTENSIONS.md): `rest...` makes the macro variadic, and
// `rest` stands where `__VA_ARGS__` would ([cpp.replace.general]/12, [cpp.subst]/2): it is
// macro-replaced unless next to `#` or `##`, stringized with its commas, and may be omitted.
// Linux's <linux/stddef.h> defines `__struct_group(TAG, NAME, ATTRS, MEMBERS...)` this way.
#define ONE 1
#define F(a, rest...) f(a, rest)
#define S(rest...) #rest
#define C(a, rest...) a ## rest
#define P(rest...) p(rest ## 1)
#define O(rest...) o(__VA_OPT__(x) rest)
#define T(a, rest...) t(a, rest)
#define group(TAG, NAME, ATTRS, MEMBERS...) \
  union { struct { MEMBERS } ATTRS; struct TAG { MEMBERS } ATTRS NAME; } ATTRS
F(1, 2, 3);
F(1);
F(1, ONE, (2, 3));
S(a , b,c);
S();
C(x, ONE);
C(x);
P(ONE);
O();
O(ONE);
T(1, T(2, 3));
group(tag, name, , int a; int b;);
