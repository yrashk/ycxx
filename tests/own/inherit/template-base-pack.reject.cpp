// #1645: [class.derived.general], [temp.variadic], [class.mi]/3:
// Error cases for base-specifier pack expansions.

struct A {
  int a;
};
struct B {
  int b;
};
struct Incomplete;
struct Final final {};
union U {
  int x;
};

template <class T>
using EraseA = A;

template <class... Ts>
struct Pack {};

// 1. Unexpanded parameter pack in base-specifier.
template <class... Bs>
struct UnexpDirect : Bs {};  //! error

template <class... Ts>
struct UnexpErased : EraseA<Ts> {};  //! error

template <class T>
T make_t();
template <class... Ts>
struct UnexpDecltype : decltype(make_t<Ts>()) {};  //! error

// 2. Pack expansion with no unexpanded parameter pack.
struct NonTemplEllipsis : A... {};  //! error

template <class... Ts>
struct AlreadyExpanded : Pack<Ts...>... {};  //! error

template <class... Bs>
struct PackIndexNoPack : Bs...[0]... {};  //! error

// 3. Duplicate direct base after expansion ([class.mi]/3).
template <class... Bs> struct DupPack : Bs... {}; DupPack<A, A> dup_pack;  //! error
template <class... Bs> struct MixedDup : A, Bs... {}; MixedDup<A> dup_fixed_pack;  //! error
template <class... Ts> struct ErasedDup : EraseA<Ts>... {}; ErasedDup<int, double> dup_erased;  //! error

// 4. Non-class, incomplete, final, or union expanded base.
template <class... Bs> struct NonClass : Bs... {}; NonClass<int> non_class_base;  //! error
template <class... Bs> struct IncBase : Bs... {}; IncBase<Incomplete> incomplete_base;  //! error
template <class... Bs> struct FinalBase : Bs... {}; FinalBase<Final> final_base;  //! error
template <class... Bs> struct UnionBase : Bs... {}; UnionBase<U> union_base;  //! error

// 5. Erased alias argument failure on non-empty pack.
template <class... Ts> struct BadErasedElem : EraseA<typename Ts::Missing>... {}; BadErasedElem<int> bad_erased;  //! error

// 6. Pack length mismatch in a single base-specifier pattern.
template <unsigned long... Is> struct IndexSeq {};
template <unsigned long I, class T> struct Leaf {};
template <class Seq, class... Ts> struct Mismatch;
template <unsigned long... Is, class... Ts> struct Mismatch<IndexSeq<Is...>, Ts...> : Leaf<Is, Ts>... {}; Mismatch<IndexSeq<0>, int, long> mismatch_inst;  //! error

// 7. Pack-index-specifier inside template argument consumes its pack, leaving nothing for `...`.
template <class T> struct Box { T v; };
template <class... Ts> struct BoxPackIndexNoPack : Box<Ts...[0]>... {};  //! error

// 8. Local class inside a function template diagnoses duplicate expanded direct bases.
template <class... Bs> int fn_local_dup() { struct Local : EraseA<Bs>... {}; return sizeof(Local); } int local_dup_call = fn_local_dup<int, double>();  //! error

