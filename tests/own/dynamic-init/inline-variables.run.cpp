// #368: an inline variable and an inline static data member initialized by code, in declaration
// order with the unit's other dynamic initialization ([basic.start.dynamic]/1, [dcl.inline],
// [class.static.data]/4), each once under its guard. unit.linux_inline_dynamic_init links two units.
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
int main() { return first == 1 && iv == 2 && C::m == 3 && made.v == 4 && last == 5 && calls == 5 ? 0 : 1; }
