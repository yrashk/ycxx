// #1614 [temp.inst], [expr.prim.lambda.closure], [expr.const]
// A closure from a function template's body passed to a constexpr function template, outside
// `if consteval`: the shape of libycxx's use_facet and __raise_with. Checking whether the callee's
// specialization is an immediate function while reading the uninstantiated body must not make
// the pattern's closure a native root; each specialization's own closure is emitted.
int handled;

template <class Make>
constexpr int raise_with(int kind, Make&& make) {
  handled = kind;
  return kind > 1 ? static_cast<Make&&>(make)() : 0;
}

template <class Facet>
const Facet& use(const Facet* p, int kind) {
  if (p == nullptr || kind > 1) raise_with(kind, [kind] { return kind * 10; });
  return *p;
}

template <class T>
int made(T kind) {
  return raise_with(int(kind), [kind] { return int(kind) + 100; });
}

int main() {
  int x = 5;
  if (use(&x, 0) != 5 || handled != 0) return 1;
  if (use(&x, 2) != 5 || handled != 2) return 2;
  if (made(3) != 103 || handled != 3) return 3;
  if (made(1L) != 0 || handled != 1) return 4;
  return 0;
}
