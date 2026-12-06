// CHECKS: show-2 show-2-2 pick s-result nested box
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  const Path p{};
  checks.fail_if("show-2", (show('a', p) != 2) ? true : false);
  checks.fail_if("show-2-2", (show(1.0, p) != 2 * static_cast<int>(sizeof(double))) ? true : false);
  checks.fail_if("pick", (pick<long>(p) != 7L) ? true : false);
  stream<short, int> s;
  checks.fail_if("s-result", ((s << p) != static_cast<int>(sizeof(short))) ? true : false);
  checks.fail_if("nested", (nested<char, short>(Box<char>{}) != 1 + static_cast<int>(sizeof(short))) ? true : false);
  checks.fail_if("box", (box<double>(Box<int>{}) != static_cast<int>(sizeof(int) + sizeof(double))) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
