// #1783: an empty list gives a static member's array no bound ([dcl.array]/8, [dcl.init.aggr]/12).
struct A {
  static constexpr int e[] = {}; //! error
};
int main() { return 0; }
