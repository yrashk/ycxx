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
int main() {
  Storage<Seq<0, 1, 2>, int, char, long> s(0, 4, 'c', 9L);
  if (static_cast<Leaf<0, int>&>(s).value != 4 || static_cast<Leaf<1, char>&>(s).value != 'c' ||
      static_cast<Leaf<2, long>&>(s).value != 9) return 1;
  Storage<Seq<0, 1>, long, short> t('x', 5, 6);
  if (static_cast<Leaf<0, long>&>(t).value != 5 || static_cast<Leaf<1, short>&>(t).value != 6) return 2;
  Boxes<int, long> b(1, 2L);
  if (static_cast<Box<int>&>(b).v != 2 || static_cast<Box<long>&>(b).v != 3) return 4;
  Qualified<int, char> qs(3, 'c');
  if (static_cast<q::Q<int>&>(qs).v != 3 || static_cast<q::Q<char>&>(qs).v != 'c') return 5;
  Storage<Seq<>> e(0);
  (void)e;
  Probes<7, 8, 9> p;  // bases are initialized in declaration order ([class.base.init]/13)
  return order[0] == 7 && order[1] == 8 && order[2] == 9 && static_cast<Probe<9>&>(p).seen == 2 ? 0 : 3;
}
