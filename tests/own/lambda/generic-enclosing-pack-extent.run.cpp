// #1127 [expr.sizeof]/5, [expr.prim.lambda.closure], [temp.variadic]
template <class... Values>
unsigned long count(Values... values) {
  return [=](auto base) { return base + sizeof...(values); }(1ul);
}

template <class... Values>
unsigned long nested_count(Values... values) {
  return [](auto base) {
    return [](auto step) { return step + sizeof...(values); }(base);
  }(2ul);
}

int main() {
  if (count() != 1 || count(1, 'a') != 3) return 1;
  if (nested_count() != 2 || nested_count(1, 'a', 2ul) != 5) return 2;
}
