// #297: [expr.prim.pack.index]/1: the id-expression names a pack; a variable or a non-pack
// template parameter is not one.
template<int N, class... Ts> int f(Ts... ts) {
  int x = 0;
  return x...[0] //! error
       + N...[0]; //! error
}
int main() { return f<1>(1, 2); }
