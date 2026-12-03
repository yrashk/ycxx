// A class-scope using-enum-declarator names a complete enumeration ([enum.udecl]/1, #1816).
struct NotEnum {};
enum class Opaque : int;
struct A {
  using enum NotEnum; //! error
};
struct B {
  using enum Opaque; //! error
};
struct C {
  using enum Missing; //! error
};
