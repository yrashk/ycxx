// CHECKS: static-cast-s static-cast-t static-cast-b static-cast-qs order-0
#include "../coverage-checks.h"
// #1267, #1645: a mem-initializer `L<Is, Ts>(…)...` for a base-specifier pack `L<Is, Ts>...`
// ([class.base.init]/15, [temp.variadic]/5): a simple-template-id whose arguments name the
// packs, expanded once for each base in declared order, as libycxx's tuple storage does.
template <unsigned long... Is> struct Seq {};
template <unsigned long I, class T> struct Leaf {
  T value;
  constexpr Leaf(int, T v) : value(v) {}
};
template <class S, class... Ts> struct Storage;
template <unsigned long... Is, class... Ts>
struct Storage<Seq<Is...>, Ts...> : Leaf<Is, Ts>... {
  constexpr Storage(int tag, Ts... vs) : Leaf<Is, Ts>(tag, vs)... {}
  template <class... As> constexpr Storage(char, As... as) : Leaf<Is, Ts>(0, Ts(as))... {}
};
template <class T> struct Box {
  T v;
  constexpr Box(T x) : v(x + 1) {}
};
template <class... Ts> struct Boxes : Box<Ts>... {
  constexpr Boxes(Ts... xs) : Box<Ts>(xs)... {}
};
namespace q { template <class T> struct Q { T v; Q(int, T x) : v(x) {} }; }
template <class... Ts> struct Qualified : q::Q<Ts>... {  // a qualified one too (#1760)
  Qualified(Ts... xs) : q::Q<Ts>(0, xs)... {}
};
int order[4];
int next = 0;
template <int N> struct Probe {
  int seen;
  Probe(int) : seen(next) { order[next++] = N; }
};
template <int... Ns> struct Probes : Probe<Ns>... {
  Probes() : Probe<Ns>(0)... {}
};
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Storage<Seq<0, 1, 2>, int, char, long> s(0, 4, 'c', 9L);
  checks.fail_if("static-cast-s", (static_cast<Leaf<0, int>&>(s).value != 4 || static_cast<Leaf<1, char>&>(s).value != 'c' ||
      static_cast<Leaf<2, long>&>(s).value != 9) ? true : false);
  Storage<Seq<0, 1>, long, short> t('x', 5, 6);
  checks.fail_if("static-cast-t", (static_cast<Leaf<0, long>&>(t).value != 5 || static_cast<Leaf<1, short>&>(t).value != 6) ? true : false);
  Boxes<int, long> b(1, 2L);
  checks.fail_if("static-cast-b", (static_cast<Box<int>&>(b).v != 2 || static_cast<Box<long>&>(b).v != 3) ? true : false);
  Qualified<int, char> qs(3, 'c');
  checks.fail_if("static-cast-qs", (static_cast<q::Q<int>&>(qs).v != 3 || static_cast<q::Q<char>&>(qs).v != 'c') ? true : false);
  Storage<Seq<>> e(0);
  (void)e;
  Probes<7, 8, 9> p;  // bases are initialized in declaration order ([class.base.init]/13)
  const int final_status = order[0] == 7 && order[1] == 8 && order[2] == 9 && static_cast<Probe<9>&>(p).seen == 2 ? 0 : 3;
  checks.check("order-0", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
