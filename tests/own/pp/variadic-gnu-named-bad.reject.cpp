// GNU named variadic parameters (docs/EXTENSIONS.md): `rest...` ends the parameter list, its
// name is a parameter like the others, and it takes the place of __VA_ARGS__, which is then
// not a parameter ([cpp.replace.general]/14; GCC and Clang warn and keep it as written).
// XFAIL: clang,gcc -pedantic-errors also rejects each named variadic parameter
#define a(rest..., x) x //! error:18
#define b(x, x...) x //! error:14
#define c(rest...) __VA_ARGS__ //! error:20
#define d(rest... ) rest
#define e(rest ...) rest
int i;
