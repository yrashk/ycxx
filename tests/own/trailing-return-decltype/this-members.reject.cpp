// #2181 [expr.prim.this]/3-4: `this` does not appear in a static member function's declaration
// or in a friend's.
struct B {
  int base = 1;
  static auto s() -> decltype(this) { return nullptr; }  //! error
  static auto t() -> decltype(this->base) { return 0; }  //! error
  friend auto f(B) -> decltype(this);  //! error
};
int main() {}
