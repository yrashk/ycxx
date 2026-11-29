// #1645: [class.derived.general], [temp.variadic]:
// Syntax/sema coverage for pack expansion in class template base-specifier lists
// (runs in syntax mode on Linux as well as macOS).

struct A {
  int a;
};
struct B {
  int b;
};
struct C {
  int c;
};
struct E1 {};
struct E2 {};

template <class... Bases>
struct Derived : Bases... {};

static_assert(sizeof(Derived<>) == 1);
static_assert(__is_empty(Derived<>));
static_assert(sizeof(Derived<A, B>) == sizeof(A) + sizeof(B));
static_assert(__is_base_of(A, Derived<A, B>));
static_assert(__is_base_of(B, Derived<A, B>));
static_assert(!__is_base_of(C, Derived<A, B>));
static_assert(__is_empty(Derived<E1, E2>));

// Mixed fixed + pack + tail bases.
template <class... Bases>
struct Mixed : A, Bases..., C {
  int tail = 99;
};
static_assert(__is_base_of(A, Mixed<>));
static_assert(__is_base_of(C, Mixed<>));
static_assert(__is_base_of(B, Mixed<B>));

// Virtual and access-qualified base-specifier pack expansions.
struct VBase {
  int v = 1;
};
template <class... Bases>
struct Priv : private Bases... {
  int get_a() { return this->a; }
};
static_assert(sizeof(Priv<>) == 1);
static_assert(sizeof(Priv<A, B>) == sizeof(A) + sizeof(B));

template <class... Bases>
struct Virt : virtual Bases... {};
static_assert(sizeof(Virt<>) == 1);
static_assert(__is_base_of(VBase, Virt<VBase>));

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

// Dependent-base lookup: pack expansion counts as a dependent base even for erased aliases.
template <class... Ts>
struct ErasedLookup : Erase<Ts>... {
  int f() { return this->a; }
};
int test_erased(ErasedLookup<int>& e) { return e.f(); }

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

// Whole-pack uses (sizeof..., nested expansion, pack-index) alongside outer pack expansion.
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
static_assert(__is_base_of(TagSz<A, 2>, S_sizeof<A, B>));
static_assert(__is_base_of(TagSz<B, 2>, S_sizeof<A, B>));
static_assert(__is_base_of(Pair<A, Pack<A, B>>, S_nested<A, B>));
static_assert(__is_base_of(Pair<B, Pack<A, B>>, S_nested<A, B>));
static_assert(__is_base_of(Pair<A, A>, S_index<A, B>));
static_assert(__is_base_of(Pair<A, B>, S_index<A, B>));

// Pack-index-specifier inside template-argument list consumes its pack ([dcl.type.pack.index], [temp.variadic]/5).
template <class T>
struct Box {
  T v{};
};
template <class... Ts>
struct BaseIndex : Box<Ts...[0]> {};
static_assert(__is_base_of(Box<A>, BaseIndex<A, B>));

template <class Seq, class... Ts>
struct PickBox;
template <unsigned long... Is, class... Ts>
struct PickBox<IndexSeq<Is...>, Ts...> : Box<Ts...[Is]>... {};
static_assert(__is_base_of(Box<A>, PickBox<IndexSeq<0>, A, B>));
static_assert(!__is_base_of(Box<B>, PickBox<IndexSeq<0>, A, B>));

// Local classes inside function templates with pack-expansion bases.
template <class... Bs>
int fn_local_pack() {
  struct Local : Bs... {
    int x = 1;
  };
  return sizeof(Local);
}
template <class... Bs>
int fn_local_erase() {
  struct Local : Erase<Bs>... {
    int x = 2;
  };
  return sizeof(Local);
}
int test_local_pack() { return fn_local_pack<>() + fn_local_pack<A, B>() + fn_local_erase<>() + fn_local_erase<int>(); }

// Multi-scope local class combining non-pack replayable base and pack bases.
template <class T>
using EraseB = B;
template <class... Bs>
struct LocalMultiScope {
  template <class... Cs>
  int f() {
    struct Local : EraseB<Bs...[0]>, Bs..., Cs... {
      int v = 3;
    };
    return sizeof(Local);
  }
};
template <class T>
int fn_lambda_local() {
  auto gl = [](auto) {
    struct Local : Erase<T> {
      int v = 2;
    };
    return sizeof(Local);
  };
  return gl(0);
}
int test_local_multi_scope() { return LocalMultiScope<A>{}.f<C>() + fn_lambda_local<int>(); }


