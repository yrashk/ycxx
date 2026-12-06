// CHECKS: kv-value-6 kv-value-7 constant-value outer templated ptr-operator m-slot-key through
// CHECKS: destroyed
#include "../coverage-checks.h"
// #2150: `x->m` for a class object `x` is `(x.operator->())->m`, repeated while the result is a
// class object ([over.ref], [expr.ref]/2). Data members, member function calls, conversion
// functions and destructor calls all go through it.
// EXIT: 0
int destroyed;

struct KV {
  int key;
  int value;
  int sum() const { return key + value; }
  int& slot() { return value; }
  operator long() const { return key * 100L; }
  ~KV() { ++destroyed; }
};

// Const and non-const overloads: the object's cv-qualification selects one.
struct Ptr {
  KV* p;
  const KV* other = nullptr;
  KV* operator->() { return p; }
  const KV* operator->() const { return other; }
};

// The chain: Outer's operator-> returns a Middle by value, whose operator-> gives the pointer.
struct Middle {
  KV* p;
  KV* operator->() const { return p; }
};
struct Outer {
  KV* p;
  Middle operator->() const { return Middle{p}; }
};

// A member template operator->, and one inherited from a base.
struct Templated {
  KV* p;
  template <class T = KV> T* operator->() const { return p; }
};
struct Base {
  KV* p;
  KV* operator->() const { return p; }
};
struct Derived : Base {};

// A class template's iterator, used from another class template's member function.
template <class A, class B> struct Pair {
  A first;
  B second;
};
template <class T> struct Iter {
  T* p;
  T* operator->() const { return p; }
};
template <class T> struct Map {
  T slot;
  Map() : slot{0, 0} {}
  Pair<Iter<T>, bool> try_emplace(int k) {
    slot.key = k;
    return {Iter<T>{&slot}, true};
  }
  int& operator[](int k) { return try_emplace(k).first->value; }
};

template <class P> int through(const P& p) { return p->value; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  KV kv{2, 5};
  Ptr ptr{&kv};
  ptr->value += 1;
  checks.fail_if("kv-value-6", (kv.value != 6 || ptr->sum() != 8) ? true : false);
  ptr->slot() = 7;
  checks.fail_if("kv-value-7", (kv.value != 7) ? true : false);
  const KV other{10, 20};
  const Ptr constant{&kv, &other};
  checks.fail_if("constant-value", (constant->value != 20 || constant->sum() != 30) ? true : false);
  checks.fail_if("outer", (Outer{&kv}->value != 7 || Outer{&kv}->sum() != 9) ? true : false);
  checks.fail_if("templated", (Templated{&kv}->key != 2 || Derived{{&kv}}->value != 7) ? true : false);
  checks.fail_if("ptr-operator", (ptr->operator long() != 200) ? true : false);
  Map<KV> m;
  m[4] = 9;
  checks.fail_if("m-slot-key", (m.slot.key != 4 || m.slot.value != 9) ? true : false);
  checks.fail_if("through", (through(Iter<KV>{&kv}) != 7 || through(Derived{{&kv}}) != 7) ? true : false);
  KV* heap = new KV{1, 1};
  Ptr{heap}->~KV();
  ::operator delete(heap);
  const int final_status = destroyed == 1 ? 0 : 9;
  checks.check("destroyed", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
