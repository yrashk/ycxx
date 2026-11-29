// #297: [expr.prim.pack.index]/2: the index is less than the number of elements, also of a
// non-type template parameter pack.
template<int... V> int f() {
  return V...[2]; //! error
}
int main() { return f<1, 2>(); }
