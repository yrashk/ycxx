// #297: [expr.prim.pack.index]/2: an empty pack has no element to select.
template<class... Ts> int f(Ts... ts) {
  return ts...[0]; //! error
}
int main() { return f(); }
