// #3738: a variable declared with a placeholder and a type-dependent initializer is named by a
// type-dependent id-expression ([temp.dep.expr]/3), so `first != last` finds the iterator's hidden
// friend operator== at instantiation ([temp.dep.candidate], [over.match.oper]/3.4). libycxx's
// ranges::min, max and minmax compare `auto first = ranges::begin(r)` with its end.
// EXIT: 0
template <class R> bool nonempty(R&& r) {
  auto first = r.begin();
  auto last = r.end();
  return first != last;
}
template <class R> bool singleton(R& r) {
  const auto first = r.begin();
  auto&& last = r.end();
  return !(first == last) && first.p + 1 == last.p;
}

namespace n {
struct It {
  int* p;
  friend bool operator==(const It& a, const It& b) { return a.p == b.p; }
};
struct Range {
  int x[3];
  int size;
  It begin() { return {x}; }
  It end() { return {x + size}; }
};
}

int main() {
  n::Range full{{1, 2, 3}, 3}, empty{{}, 0};
  if (!nonempty(full) || nonempty(empty)) return 1;
  n::Range one{{7}, 1};
  return singleton(one) && !singleton(full) ? 0 : 2;
}
