// #1825: a class with a member that default-initialization leaves uninitialized is not
// const-default-constructible, so a constexpr variable of it needs an initializer
// ([dcl.init.general]/8, [expr.const.init]).
struct Indeterminate { int x; };
constexpr Indeterminate global; //! error
int main() {
  constexpr Indeterminate local; //! error
  return 0;
}
