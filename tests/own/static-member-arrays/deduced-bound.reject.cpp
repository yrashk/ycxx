// #1783: an omitted bound needs an initializer that gives one ([dcl.array]/8,
// [dcl.init.aggr]/12), and a non-static data member's type is complete ([class.mem.general]).
struct A {
  static constexpr int e[] = {}; //! error
  int f[] = {1}; //! error
};
template <class... Ts> struct T {
  static constexpr int g[] = {Ts{}...}; //! error
};
T<> t;
int main() { return 0; }
