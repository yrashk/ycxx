// A class-scope using-enum-declaration's enumerators conflict with members and with other such
// declarations' enumerators ([basic.scope.scope]/4, [namespace.udecl]/10, #1816).
enum class e1 { x, y };
enum class e2 { x, z };
struct C {
  using enum e1;
  using enum e2; //! error
};
// GCC rejects the class; Clang diagnoses a use of `y` as ambiguous.
struct D {
  using enum e1; //! error
  int y;
};
