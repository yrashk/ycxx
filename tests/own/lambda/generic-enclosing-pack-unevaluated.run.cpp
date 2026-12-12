// #1127 [expr.prim.lambda.capture]/8, [temp.variadic]: a generic lambda without a capture names
// the enclosing function's pack in unevaluated operands only, which capture nothing.
// EXIT: 0
template <class... A> unsigned long sizes(A... a) {
  return [](auto k) { return k + (0ul + ... + sizeof(decltype(a))); }(0ul);
}
template <class... A> unsigned long sizes_of(A... a) {
  return [](auto k) { return k + (0ul + ... + sizeof a); }(1ul);
}

int main() {
  if (sizes() != 0 || sizes(1, 'a') != sizeof(int) + 1) return 1;
  if (sizes_of() != 1 || sizes_of(2.0) != 1 + sizeof(double)) return 2;
}
