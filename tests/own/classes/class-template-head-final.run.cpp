// `final` on the class-head of a class template, an explicit specialization and a partial
// specialization ([class.pre]/1, class-virt-specifier; [temp.expl.spec], [temp.spec.partial], #1143).
template <class T> struct S final { T t; };
template <class T> struct P { int u = 0; };
template <> struct P<int> final { int u = 1; };
template <class T> struct P<T*> final { int u = 2; };
template <class T> struct Open { T t; };
template <class T> class C final : public Open<T> {};

// A member after the class: the item splitter keeps both.
template <class T> struct Next final {
  T v;
};
int after_next = 3;

static_assert(__is_final(S<int>));
static_assert(__is_final(const S<char>));
static_assert(__is_final(C<int>));
static_assert(__is_final(P<int>));
static_assert(__is_final(P<long*>));
static_assert(!__is_final(P<long>));
static_assert(!__is_final(Open<int>));
static_assert(__is_final(Next<int>));

S<int> s{4};

int main() {
  P<int> a;
  P<int*> b;
  P<char> c;
  Next<int> n{5};
  return s.t == 4 && a.u == 1 && b.u == 2 && c.u == 0 && n.v == 5 && after_next == 3 ? 0 : 1;
}
