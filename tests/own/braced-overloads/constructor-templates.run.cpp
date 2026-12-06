// CHECKS: m-insert put take over arity pick hold
#include "../coverage-checks.h"
// [over.ics.list]/7, [over.match.list]/1.2, [temp.deduct.call]/1: a braced argument converts to a
// class template specialization, or a class with constructor templates or class-valued clauses,
// by the constructor its list-initialization selects. That is a user-defined conversion sequence,
// so `f(P&&)` ranks above `f(const P&)` ([over.ics.rank]/3.2.3). A template parameter `Q&&` is
// not deduced from a list (#231).
// EXIT: 0
template <class T> struct remove_ref { using type = T; };
template <class T> struct remove_ref<T&> { using type = T; };
template <class T> T&& fwd(typename remove_ref<T>::type& t) { return static_cast<T&&>(t); }

struct Counted { int v; Counted(int x = 0) : v(x) {} };

// As std::pair: a constructor and a constructor template.
template <class A, class B> struct Pair {
  A first;
  B second;
  Pair() : first(), second() {}
  Pair(const A& a, const B& b) : first(a), second(b) {}
  template <class U, class V> Pair(U&& u, V&& v) : first(fwd<U>(u)), second(fwd<V>(v)) {}
};

// As std::map::insert.
struct Map {
  int last = 0;
  int insert(const Pair<const int, Counted>& p) { last = p.second.v; return 1; }
  int insert(Pair<const int, Counted>&& p) { last = p.second.v + 1000; return 2; }
  template <class Q> int insert(Q&&) { return 3; }
};

// A class template specialization with an ordinary constructor only, and an aggregate one.
template <class A, class B> struct Plain {
  A a;
  B b;
  Plain(const A& x, const B& y) : a(x), b(y) {}
};
template <class T> struct Range { const T* begin; unsigned long size; };
int put(const Plain<const int, Counted>& p) { return 1 + p.b.v; }
int put(Plain<const int, Counted>&& p) { return 2 + p.b.v; }
int put(Range<Plain<const int, Counted>>) { return 4; }

int take(Pair<int, long> p) { return int(p.first + p.second); }
int over(Pair<int, int>) { return 1; }
int over(int) { return 2; }
struct Three { Three(int, int, int) {} };
int arity(Pair<int, int>) { return 1; }
int arity(Three) { return 2; }

// A class-valued clause of a non-template class with constructors.
struct A { int v; A(int x) : v(x) {} };
struct B { int v; B(int x) : v(x) {} };
struct Box { int v; template <class T> Box(T t, A a) : v(int(t) + a.v) {} };
struct Other { Other(int, int) {} };
int pick(Box b) { return b.v; }
int pick(Other) { return -1; }
struct Holder { A a; B b; Holder(A x, B y) : a(x), b(y) {} };
int hold(Holder h) { return h.a.v + h.b.v; }
int hold(int) { return -1; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Map m;
  checks.fail_if("m-insert", (m.insert({4, Counted(40)}) != 2 || m.last != 1040) ? true : false);
  checks.fail_if("put", (put({4, Counted(40)}) != 42) ? true : false);
  checks.fail_if("take", (take({1, 2}) != 3) ? true : false);
  checks.fail_if("over", (over({1, 2}) != 1) ? true : false);
  checks.fail_if("arity", (arity({1, 2}) != 1 || arity({1, 2, 3}) != 2) ? true : false);
  checks.fail_if("pick", (pick({1, A(2)}) != 3) ? true : false);
  checks.fail_if("hold", (hold({A(1), B(2)}) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
