// #1400: a base-class pack named as a mem-initializer-id without `...` ([temp.variadic]: a pack
// outside every pack expansion).
template<class... Bs> struct D : Bs... {
  D(int x) : Bs(x) {} //! error
};
int main() { return 0; }
