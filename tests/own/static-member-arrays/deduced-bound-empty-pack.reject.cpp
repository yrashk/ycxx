// XFAIL: clang Clang 23 accepts the zero-size array from an empty pack in an instantiation as an extension.
// XFAIL: gcc GCC 16 accepts the zero-size array from an empty pack in an instantiation as an extension.
// #1783: a specialization whose pack is empty gives the list no elements, so no bound
// ([dcl.array]/8, [dcl.init.aggr]/12, [temp.variadic]/5).
template <class... Ts> struct T {
  static constexpr int g[] = {Ts{}...}; //! error
};
T<> t;
int main() { return 0; }
