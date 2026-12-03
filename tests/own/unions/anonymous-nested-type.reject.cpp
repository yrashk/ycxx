// #1747: [class.union.anon]/1: nested types are not declared within an anonymous union. (An
// unnamed union there is a GCC and Clang extension: docs/compatibility.toml.)
struct Class { union { struct N { int z; } n; int q; }; }; //! error
struct Enum { union { enum E { x } e; int b; }; }; //! error
