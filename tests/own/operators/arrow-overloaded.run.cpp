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

int main() {
  KV kv{2, 5};
  Ptr ptr{&kv};
  ptr->value += 1;
  if (kv.value != 6 || ptr->sum() != 8) return 1;
  ptr->slot() = 7;
  if (kv.value != 7) return 2;
  const KV other{10, 20};
  const Ptr constant{&kv, &other};
  if (constant->value != 20 || constant->sum() != 30) return 3;
  if (Outer{&kv}->value != 7 || Outer{&kv}->sum() != 9) return 4;
  if (Templated{&kv}->key != 2 || Derived{{&kv}}->value != 7) return 5;
  if (ptr->operator long() != 200) return 6;
  Map<KV> m;
  m[4] = 9;
  if (m.slot.key != 4 || m.slot.value != 9) return 7;
  if (through(Iter<KV>{&kv}) != 7 || through(Derived{{&kv}}) != 7) return 8;
  KV* heap = new KV{1, 1};
  Ptr{heap}->~KV();
  ::operator delete(heap);
  return destroyed == 1 ? 0 : 9;
}
