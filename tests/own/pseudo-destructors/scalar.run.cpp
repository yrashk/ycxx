// #765 [expr.prim.id.dtor], [basic.life]: a pseudo-destructor call ends a scalar object's lifetime
// and does nothing else. The type-name is a typedef-name, an alias or a template parameter.
// EXIT: 0
using Word = unsigned long;
typedef int Int;
using ConstInt = const int;
enum Colour { red, green };
using Pointer = int*;

void finish(Word& word) { word.~Word(); }

template <class T> constexpr void destroy_at(T* p) noexcept { p->~T(); }
template <class T> void destroy_ref(T& r) { r.~T(); }

template <class T> struct Holder {
  T value;
  void end() { value.~T(); }
  using type = T;
  static void end_through(type* p) { p->~type(); }
};

int calls;
int* counted(int* p) {
  ++calls;
  return p;
}

static_assert(noexcept(destroy_at((int*)nullptr)));

int main() {
  Word w = 1;
  finish(w);
  int i = 3;
  destroy_at(&i);
  i = 4;
  i.~Int();
  i = 5;
  Int* ip = &i;
  ip->~Int();
  const int c = 6;
  c.~ConstInt();
  (&c)->~Int();
  double d = 1.5;
  destroy_ref(d);
  Colour col = green;
  destroy_at(&col);
  col.~Colour();
  int x = 7;
  Pointer p = &x;
  p.~Pointer();
  destroy_at(&p);
  Holder<long> h{8};
  h.end();
  char ch = 'a';
  Holder<char>::end_through(&ch);
  counted(&i)->~Int();
  static_assert(noexcept(i.~Int()));
  decltype(i.~Int())* none = nullptr;
  (void)none;
  return calls - 1;
}
