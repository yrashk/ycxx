// CHECKS: m-kinds m-ptr m-items-2 m-boxed-v m-count n-kinds x-value
#include "../coverage-checks.h"
// ζ c2 (#88): data members whose types depend on the template parameters: T, T*, T[N], a
// reference T&, a specialization of another class template Box<T>, and members of two
// independent parameters; their types are checked through overloads on pointers
// ([temp.class], [temp.dep.type], [class.mem]).
// EXIT: 0
int id(int*) { return 1; }
int id(long*) { return 2; }
int id(char*) { return 3; }
int id(int**) { return 4; }
int id(long**) { return 5; }

template<class T>
struct Box {
  T v;
};

template<class T, class U, int N>
struct Mixed {
  T value;
  T* ptr;
  U items[N];
  Box<T> boxed;
  int kinds() { return id(&value) * 1000 + id(&ptr) * 100 + id(&items[0]) * 10 + id(&boxed.v); }
  int count() const { return N; }
};

template<class T>
struct Ref {
  T& target;
  void set(T x) { target = x; }
};

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int x = 5;
  Mixed<int, char, 3> m{1, &x, {'a', 'b', 'c'}, {2}};
  checks.fail_if("m-kinds", (m.kinds() != 1431) ? true : false);
  checks.fail_if("m-ptr", (*m.ptr != 5) ? true : false);
  checks.fail_if("m-items-2", (m.items[2] != 'c') ? true : false);
  checks.fail_if("m-boxed-v", (m.boxed.v != 2) ? true : false);
  checks.fail_if("m-count", (m.count() != 3) ? true : false);
  Mixed<long, long, 1> n{1L, nullptr, {2L}, {3L}};
  checks.fail_if("n-kinds", (n.kinds() != 2522) ? true : false);
  Ref<int> r{x};
  r.set(9);
  checks.fail_if("x-value", (x != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
