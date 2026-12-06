// CHECKS: object-a m-a static-cast-ts tt-w1 in-a static-cast-s1 static-cast-s2 fn-local-erase
#include "../coverage-checks.h"
// #1645: [class.derived.general], [temp.variadic]:
// Pack expansion in class template base-specifier lists, including empty packs,
// declared-order layout, conversions, mixed fixed+pack bases, partial specializations
// (libycxx tuple storage shape), non-type packs, template-template packs, decltype,
// erased aliases, and nested classes.

struct A {
  int a;
};
struct B {
  int b;
};
struct C {
  int c;
};

template <class... Bases>
struct Derived : Bases... {};

static_assert(sizeof(Derived<>) == 1);
static_assert(__is_empty(Derived<>));
static_assert(__is_base_of(A, Derived<A, B>));
static_assert(__is_base_of(B, Derived<A, B>));
static_assert(!__is_base_of(C, Derived<A, B>));

// Mixed fixed + pack + tail bases.
template <class... Bases>
struct Mixed : A, Bases..., C {
  int tail = 99;
};
static_assert(__is_base_of(A, Mixed<>));
static_assert(__is_base_of(C, Mixed<>));
static_assert(__is_base_of(B, Mixed<B>));

// Non-type template parameter pack and libycxx tuple storage partial specialization shape.
template <unsigned long... Is>
struct IndexSeq {};

template <unsigned long I, class T>
struct TupleLeaf {
  T value{};
};

template <class Seq, class... Ts>
struct TupleStorage;

template <unsigned long... Is, class... Ts>
struct TupleStorage<IndexSeq<Is...>, Ts...> : TupleLeaf<Is, Ts>... {};

static_assert(sizeof(TupleStorage<IndexSeq<>>) == 1);
static_assert(__is_base_of(TupleLeaf<0, int>, TupleStorage<IndexSeq<0, 1>, int, long>));
static_assert(__is_base_of(TupleLeaf<1, long>, TupleStorage<IndexSeq<0, 1>, int, long>));

// Template-template parameter pack.
template <class T>
struct Wrap1 {
  T w1{};
};
template <class T>
struct Wrap2 {
  T w2{};
};
template <template <class> class... TTs>
struct FromTTs : TTs<int>... {};
static_assert(__is_base_of(Wrap1<int>, FromTTs<Wrap1, Wrap2>));
static_assert(__is_base_of(Wrap2<int>, FromTTs<Wrap1, Wrap2>));

// decltype(...)... base-specifier pack expansion.
template <class T>
T make_base();
template <class... Ts>
struct FromDecltype : decltype(make_base<Ts>())... {};
static_assert(__is_base_of(A, FromDecltype<A, B>));
static_assert(__is_base_of(B, FromDecltype<A, B>));

// Erased alias with dependent argument: empty pack succeeds without evaluating Ts::Missing.
template <class T>
using Erase = A;
template <class... Ts>
struct FromErased : Erase<typename Ts::Missing>... {};
static_assert(sizeof(FromErased<>) == 1);

// Nested class inheriting enclosing class template's parameter pack.
template <class... Bs>
struct Outer {
  struct Inner : Bs... {};
};
static_assert(sizeof(Outer<>::Inner) == 1);
static_assert(__is_base_of(A, Outer<A, B>::Inner));
static_assert(__is_base_of(B, Outer<A, B>::Inner));

// Pack-index expansion Bs...[Is]...
template <class Seq, class... Bs>
struct Pick;
template <unsigned long... Is, class... Bs>
struct Pick<IndexSeq<Is...>, Bs...> : Bs...[Is]... {};
static_assert(sizeof(Pick<IndexSeq<>, A, B>) == 1);
static_assert(__is_base_of(B, Pick<IndexSeq<1, 0>, A, B>));
static_assert(__is_base_of(A, Pick<IndexSeq<1, 0>, A, B>));

// Whole-pack uses alongside outer expansion and local class in function template.
template <class T, unsigned long N>
struct TagSz {
  unsigned long n = N;
};
template <class T, class U>
struct Pair {
  int x = 1;
};
template <class... Ts>
struct Pack {
  static constexpr int size = sizeof...(Ts);
};
template <class... Ts>
struct S_sizeof : TagSz<Ts, sizeof...(Ts)>... {};
template <class... Ts>
struct S_nested : Pair<Ts, Pack<Ts...>>... {};
template <class... Ts>
struct S_index : Pair<Ts...[0], Ts>... {};

template <class... Bs>
int fn_local_erase() {
  struct Local : Erase<Bs>... {
    int x = 2;
  };
  return sizeof(Local);
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  // Exact issue #1645 reproducer.
  Derived<A, B> object{};
  static_cast<A&>(object).a = 19;
  static_cast<B&>(object).b = 23;
  checks.fail_if("object-a", (object.a + object.b != 42) ? true : false);

  Mixed<B> m{};
  static_cast<A&>(m).a = 1;
  static_cast<B&>(m).b = 2;
  static_cast<C&>(m).c = 3;
  checks.fail_if("m-a", (m.a + m.b + m.c != 6 || m.tail != 99) ? true : false);

  TupleStorage<IndexSeq<0, 1>, int, long> ts{};
  static_cast<TupleLeaf<0, int>&>(ts).value = 10;
  static_cast<TupleLeaf<1, long>&>(ts).value = 32;
  checks.fail_if("static-cast-ts", (static_cast<TupleLeaf<0, int>&>(ts).value + static_cast<TupleLeaf<1, long>&>(ts).value != 42) ? true : false);

  FromTTs<Wrap1, Wrap2> tt{};
  tt.w1 = 7;
  tt.w2 = 8;
  checks.fail_if("tt-w1", (tt.w1 + tt.w2 != 15) ? true : false);

  Outer<A, B>::Inner in{};
  in.a = 4;
  in.b = 5;
  checks.fail_if("in-a", (in.a + in.b != 9) ? true : false);

  S_sizeof<A, B> s1{};
  S_nested<A, B> s2{};
  S_index<A, B> s3{};
  checks.fail_if("static-cast-s1", (static_cast<TagSz<A, 2>&>(s1).n != 2 || static_cast<TagSz<B, 2>&>(s1).n != 2) ? true : false);
  checks.fail_if("static-cast-s2", (static_cast<Pair<A, Pack<A, B>>&>(s2).x != 1 || static_cast<Pair<A, B>&>(s3).x != 1) ? true : false);
  checks.fail_if("fn-local-erase", (fn_local_erase<>() != sizeof(int) || fn_local_erase<int>() != 2 * sizeof(int)) ? true : false);

  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
