// A class-scope using-enum-declaration's enumerators conflict with members and with other such
// declarations' enumerators ([basic.scope.scope]/4, [namespace.udecl]/10, #1816).
enum class e1 { x, y };
enum class e2 { x, z };
struct C {
  using enum e1;
  using enum e2; //! error
};
// GCC rejects the class at `y`; Clang accepts it and diagnoses a use of `y` as ambiguous
// (docs/compatibility.toml, class-using-enum-member-conflict).
struct D {
  using enum e1; //! error[ycxx]
  int y; //! error[gcc]
};
