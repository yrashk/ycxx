// CHECKS: get-3 get-4-l addr l-v kind-1 kind-2 kind-3 inner pair-kinds depth-1 depth-2
#include "../coverage-checks.h"
// ζ c2 (#88): function templates deduce their parameters from a class template specialization
// in the argument's type: T from const Box<T>&, from Box<T>*, from a nested Box<Box<T>>&, two
// parameters from Pair<T, U>&, and partial ordering prefers the more specialized
// Box<Box<T>>& over Box<T>& ([temp.deduct.type], [temp.deduct.call], [temp.func.order]).
// EXIT: 0
int id(int*) { return 1; }
int id(long*) { return 2; }
int id(char*) { return 3; }

template<class T>
struct Box {
  T v;
};

template<class T, class U>
struct Pair {
  T first;
  U second;
};

template<class T>
T get(const Box<T>& b) { return b.v; }

template<class T>
T* addr(Box<T>* p) { return &p->v; }

template<class T>
int kind(Box<T>&) { T t = 0; return id(&t); }

template<class T>
T inner(Box<Box<T>>& b) { return b.v.v; }

template<class T, class U>
int pair_kinds(Pair<T, U>& p) { return id(&p.first) * 10 + id(&p.second); }

template<class T>
int depth(Box<T>&) { return 1; }

template<class T>
int depth(Box<Box<T>>&) { return 2; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Box<int> a{3};
  checks.fail_if("get-3", (get(a) != 3) ? true : false);
  Box<long> l{4L};
  checks.fail_if("get-4-l", (get(l) != 4L) ? true : false);
  checks.fail_if("addr", (addr(&a) != &a.v) ? true : false);
  *addr(&l) = 9L;
  checks.fail_if("l-v", (l.v != 9L) ? true : false);
  Box<char> c{'c'};
  checks.fail_if("kind-1", (kind(a) != 1) ? true : false);
  checks.fail_if("kind-2", (kind(l) != 2) ? true : false);
  checks.fail_if("kind-3", (kind(c) != 3) ? true : false);
  Box<Box<int>> bb{{8}};
  checks.fail_if("inner", (inner(bb) != 8) ? true : false);
  Pair<long, char> p{1L, 'x'};
  checks.fail_if("pair-kinds", (pair_kinds(p) != 23) ? true : false);
  checks.fail_if("depth-1", (depth(a) != 1) ? true : false);
  checks.fail_if("depth-2", (depth(bb) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
