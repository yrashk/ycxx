// #297: [dcl.type.pack.index]/1: the index of a pack-index-expression is a converted constant
// expression of type std::size_t, which a floating-point value is not.
template<class... Ts> int f(Ts... ts) {
  return ts...[1.0]; //! error
}
int main() { return f(1, 2); }
