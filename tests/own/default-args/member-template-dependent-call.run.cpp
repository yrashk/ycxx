// #2596: a template's definition calls a member function template of a non-dependent object with
// dependent explicit template arguments, and the callee's default argument depends on its own
// parameters. The default is instantiated with the call's instantiation ([temp.inst]/12,
// [dcl.fct.default]), as `<filesystem>`'s `operator<<` does with `p.string<charT, traits>()`.
// EXIT: 0
template <class C> struct alloc {
  int tag = sizeof(C);
};
template <class C, class T> struct stream {};

struct Path {
  template <class C, class T = int, class A = alloc<C>>
  int string(const A& a = A()) const { return a.tag; }
  template <class C> int size(int a = sizeof(C)) const { return a; }
  template <class C> C value(C a = C(7)) const { return a; }
  template <class C, class T>
  friend int operator<<(stream<C, T>&, const Path& p) { return p.string<C, T>(); }
};

template <class C> struct Box {
  template <class U> int both(int a = sizeof(C) + sizeof(U)) const { return a; }
};

template <class C> int show(C, const Path& p) { return p.string<C>() + p.size<C>(); }
template <class C> C pick(const Path& p) { return p.value<C>(); }
template <class C, class U> int nested(const Box<C>& b) { return b.template both<U>(); }
template <class C> int box(const Box<int>& b) { return b.both<C>(); }

int main() {
  const Path p{};
  if (show('a', p) != 2) return 1;
  if (show(1.0, p) != 2 * static_cast<int>(sizeof(double))) return 2;
  if (pick<long>(p) != 7L) return 3;
  stream<short, int> s;
  if ((s << p) != static_cast<int>(sizeof(short))) return 4;
  if (nested<char, short>(Box<char>{}) != 1 + static_cast<int>(sizeof(short))) return 5;
  if (box<double>(Box<int>{}) != static_cast<int>(sizeof(int) + sizeof(double))) return 6;
  return 0;
}
