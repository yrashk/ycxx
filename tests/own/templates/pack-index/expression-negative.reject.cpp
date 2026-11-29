// #297: [expr.prim.pack.index]/2, [dcl.type.pack.index]/1: the index is a converted constant
// expression of type std::size_t, so a negative one selects no element.
template<class... Ts> int f(Ts... ts) {
  return ts...[-1]; //! error
}
int main() { return f(1, 2); }
