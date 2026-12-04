// θ step 3 (#281): a pack capture names a function parameter pack ([expr.prim.lambda.capture]/17).
template<class... T> void bad(T... values) {
  auto f = [...copies = 1] {}; //! error
}

int main() {
  int x = 1;
  auto f = [x...] { return 0; }; //! error
  bad(1);
  return f();
}
