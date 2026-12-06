// #1825: a class with a member that default-initialization leaves uninitialized is not
// const-default-constructible, so a constexpr variable of it needs an initializer
// ([dcl.init.general]/8, [expr.const.init]).
struct Indeterminate { int x; };
constexpr Indeterminate global; //! error

// [expr.const.const]: a constructor may leave a member uninitialized, but the
// resulting object cannot initialize a constexpr variable.
struct Incomplete {
  int x;
  constexpr Incomplete() {}
};

int main() {
  constexpr Indeterminate local; //! error
  constexpr Incomplete incomplete; //! error
  return 0;
}
