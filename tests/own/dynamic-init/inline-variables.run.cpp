// #368: an inline variable and an inline static data member initialized by code, each once under
// its guard ([dcl.inline], [class.static.data]/4). [basic.start.dynamic]/1 orders these partially
// ordered variables by their definitions in this unit, and each before `last`, which is defined
// after them, but leaves them unordered with `first`: GCC and ycxx run them in declaration order,
// Clang before the unit's ordered variables. unit.linux_inline_dynamic_init links two units.
// EXIT: 0
int calls = 0;
int next() { return ++calls; }
int first = next();
inline int iv = next();
struct C {
  static inline int m = next();
};
struct Made {
  int v;
  Made() : v(next()) {}
};
inline Made made;
int last = next();
int main() {
  const int seen = 1 << first | 1 << iv | 1 << C::m | 1 << made.v | 1 << last;
  return calls == 5 && seen == 0b111110 && iv < C::m && C::m < made.v && made.v < last && first < last ? 0 : 1;
}
