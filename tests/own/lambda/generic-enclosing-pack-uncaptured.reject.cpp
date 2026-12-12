// #1127 [expr.prim.lambda.capture]/8: a generic lambda without a capture-default cannot odr-use
// the enclosing function's pack.
template <class... A> int f(A... a) {
  return [](auto k) { return k + (0 + ... + a); }(1); //! error
}

int main() { return f(1, 2); }
