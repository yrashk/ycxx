// [stmt.ambig]/2: a grouped declarator followed by a parenthesized initializer.
struct Value {
  int value;
  Value(int a, int b) : value(a * 10 + b) {}
  Value operator()(int a, int b) const { return Value(value + a, b); }
};

int main() {
  int h = 4;
  Value (g)(h, 2), (q)(2, h);
  return g.value == 42 && q.value == 24 && Value(g)(1, 2).value == 432 ? 0 : 1;
}
