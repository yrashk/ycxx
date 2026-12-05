// [stmt.expand]/6. A heterogeneous list gives each body its own type.
// The init-statement runs once before the bodies run in list order.
// XFAIL: ycxx expansion statements are unsupported (#325).
int inputs;
int base() { return ++inputs; }
int main() {
  int digits = 0;
  template for (int initial = base(); auto value : {true, 2, 'c'}) {
    if constexpr (__is_same(decltype(value), bool)) digits = digits * 10 + (value ? initial : 9);
    else if constexpr (__is_same(decltype(value), int)) digits = digits * 10 + value;
    else digits = digits * 10 + (value - 'a' + 1);
  }
  return inputs != 1 || digits != 123;
}
