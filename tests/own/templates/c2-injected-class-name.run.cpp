// CHECKS: a-same-b a-same-c a-same-spelt a-self a-self-spelt a-assign-2 a-assign-b p-value d-same
#include "../coverage-checks.h"
// ζ c2 (#88): inside a class template its own name without arguments is the injected-class-name
// and means the current specialization: Box is Box<T> as a parameter type, a pointer type and a
// return type, and is interchangeable with Box<T> spelt out ([temp.local], [class.pre]).
// EXIT: 0
template<class T>
struct Box {
  T v;
  bool same(const Box& o) const { return v == o.v; }
  bool same_spelt(const Box<T>& o) const { return same(o); }
  Box* self() { return this; }
  Box<T>* self_spelt() { return self(); }
  Box& assign(const Box& o) { v = o.v; return *this; }
  void link(Box*& out) { out = this; }
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Box<int> a{1};
  Box<int> b{1};
  Box<int> c{2};
  checks.fail_if("a-same-b", (!a.same(b)) ? true : false);
  checks.fail_if("a-same-c", (a.same(c)) ? true : false);
  checks.fail_if("a-same-spelt", (!a.same_spelt(b)) ? true : false);
  checks.fail_if("a-self", (a.self() != &a) ? true : false);
  checks.fail_if("a-self-spelt", (a.self_spelt() != &a) ? true : false);
  checks.fail_if("a-assign-2", (a.assign(c).v != 2) ? true : false);
  checks.fail_if("a-assign-b", (&a.assign(b) != &a) ? true : false);
  Box<int>* p = nullptr;
  c.link(p);
  checks.fail_if("p-value", (p != &c) ? true : false);
  Box<char> d{'d'};
  Box<char> e{'d'};
  checks.fail_if("d-same", (!d.same(e)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
