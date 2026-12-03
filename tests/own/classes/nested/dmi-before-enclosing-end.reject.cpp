// A nested class's default member initializer is a complete-class context of its enclosing
// class, so it cannot be used before that class is complete ([class.mem.general]/8, CWG1397).
struct Outer {
  struct Nested { int v = later; }; static constexpr int z = Nested().v; //! error
  static constexpr int later = 6;
};
