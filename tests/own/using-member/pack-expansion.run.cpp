// #2587: a using-declarator that is a pack expansion ([namespace.udecl]/1, [temp.variadic]/5)
// declares one using-declarator for each element of the packs it names. Here the bases come from
// two packs, as `<variant>`'s `__var_funs` names every alternative's `FUN(T_i)`
// ([variant.ctor]/15); there is a static member function template; and the pack is empty.
template <unsigned long... I> struct seq {};
template <unsigned long I, class T> struct fun {
  static int f(T) { return int(I); }
  template <class U> static int g(T, U) { return int(I) + 10; }
};
template <class Seq, class... Ts> struct funs;
template <unsigned long... I, class... Ts>
struct funs<seq<I...>, Ts...> : fun<I, Ts>... {
  using fun<I, Ts>::f..., fun<I, Ts>::g...;
  static int h(long) { return 99; }
};

// Each base's member, and a member of the class itself beside them.
template <class... Bs> struct Joined : Bs... {
  using Bs::get...;
  int get() const { return 0; }
};
struct A { int get(int) const { return 1; } };
struct B { int get(const char*) const { return 2; } };

// An empty expansion declares nothing.
template <class... Bs> struct Empty : Bs... {
  using Bs::get...;
  int own() const { return 7; }
};

int main() {
  using F = funs<seq<0, 1, 2>, int, double, const char*>;
  if (F::f(1) != 0 || F::f(1.5) != 1 || F::f("s") != 2) return 1;
  if (F::g(1, 'c') != 10 || F::g("s", 1) != 12 || F::h(1) != 99) return 2;
  Joined<A, B> j;
  if (j.get() != 0 || j.get(5) != 1 || j.get("x") != 2) return 3;
  Empty<> e;
  if (e.own() != 7) return 4;
  return 0;
}
