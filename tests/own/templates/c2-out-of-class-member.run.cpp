// CHECKS: a-get-4 a-get-9 a-same-b a-same-b-2 a-self c-get arr-sum la-sum
#include "../coverage-checks.h"
// ζ c2 (#88): member functions of a class template declared in the class and defined outside it
// with template<class T> and the qualifier Box<T>::, as const and non-const members, with a
// non-type parameter, and with the injected-class-name usable after the qualifier
// ([temp.mem.func], [temp.class], [temp.local]).
// EXIT: 0
template<class T>
struct Box {
  T v;
  T get() const;
  void set(T x);
  bool same(const Box& o) const;
  Box* self();
};

template<class T>
T Box<T>::get() const { return v; }

template<class T>
void Box<T>::set(T x) { v = x; }

template<class T>
bool Box<T>::same(const Box& o) const { return v == o.get(); }

template<class T>
Box<T>* Box<T>::self() { return this; }

template<class T, int N>
struct Arr {
  T data[N];
  T sum() const;
};

template<class T, int N>
T Arr<T, N>::sum() const {
  T s = 0;
  for (int i = 0; i < N; ++i) s += data[i];
  return s;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Box<int> a{4};
  checks.fail_if("a-get-4", (a.get() != 4) ? true : false);
  a.set(9);
  checks.fail_if("a-get-9", (a.get() != 9) ? true : false);
  Box<int> b{9};
  checks.fail_if("a-same-b", (!a.same(b)) ? true : false);
  b.set(1);
  checks.fail_if("a-same-b-2", (a.same(b)) ? true : false);
  checks.fail_if("a-self", (a.self() != &a) ? true : false);
  Box<char> c{'c'};
  c.set('d');
  checks.fail_if("c-get", (c.get() != 'd') ? true : false);
  Arr<int, 3> arr{{1, 2, 3}};
  checks.fail_if("arr-sum", (arr.sum() != 6) ? true : false);
  Arr<long, 2> la{{10L, -4L}};
  checks.fail_if("la-sum", (la.sum() != 6L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
