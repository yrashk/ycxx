// #2150: a constexpr operator-> in constant evaluation ([over.ref], [expr.const]).
struct KV {
  int key;
  int value;
  constexpr int sum() const { return key + value; }
};
template <class T> struct Iter {
  T* p;
  constexpr T* operator->() const { return p; }
};
struct Outer {
  KV* p;
  constexpr Iter<KV> operator->() const { return Iter<KV>{p}; }
};

constexpr int read() {
  KV kv{3, 4};
  Iter<KV> it{&kv};
  it->value = 6;
  return it->sum() + Outer{&kv}->key;
}
static_assert(read() == 12);
