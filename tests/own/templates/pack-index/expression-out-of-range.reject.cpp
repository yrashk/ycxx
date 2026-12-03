// #297: [expr.prim.pack.index]/2: the index is less than the number of elements of the pack.
template<class... Ts> int f(Ts... ts) {
  return ts...[2]; //! error
}
int main() { return f(1, 2); }
