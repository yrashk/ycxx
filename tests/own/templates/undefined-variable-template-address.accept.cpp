// #1595: [expr.const], [temp.inst]/7, [class.mem.general]/7:
// Taking the address of an undefined variable template specialization is a valid constant expression.

template <class T>
extern const int w;
static_assert(&w<int> != nullptr);

constexpr const int* pw = &w<int>;
static_assert(pw == &w<int>);

template <const int* P>
struct Holder {
  static constexpr const int* value = P;
};
static_assert(Holder<&w<int>>::value == &w<int>);

template <class T>
extern const T arr[4];
static_assert(&arr<int>[2] - &arr<int>[0] == 2);

struct N {
  template <class T>
  static const int m;
};
static_assert(&N::m<int> != nullptr);

struct CompleteClass {
  static constexpr void ok() { static_assert(&m<int> != nullptr); }
  template <class T>
  static const int m;
};

template <class U>
struct S {
  template <class T>
  static const U m;
};
static_assert(&S<char>::m<int> != nullptr);

// Partial specialization with distinct declared type, declared without definition.
template <class T>
extern const double w<T*>;
static_assert(&w<int*> != nullptr);
static_assert(__is_same(decltype(&w<int*>), const double*));

// Dependent member type in undefined variable template declaration and partial specializations.
template <class T>
struct Box {
  using type = const T;
};
template <class T>
extern typename Box<T>::type boxed;
static_assert(&boxed<int> != nullptr);
static_assert(__is_same(decltype(&boxed<int>), const int*));

template <class T>
struct PtrBox {
  using type = const T*;
};
template <class T>
extern const int dep_partial;
template <class T>
extern typename PtrBox<T>::type dep_partial<T*>;
static_assert(__is_same(decltype(dep_partial<int*>), const int*));
constexpr const int** dep_partial_addr = &dep_partial<int*>;
static_assert(dep_partial_addr != nullptr);

template <class T>
struct DoubleBox {
  using type = const double;
};
template <class T>
extern const int dep_defined;
template <class T>
constexpr typename DoubleBox<T>::type dep_defined<T*> = 1.5;
static_assert(__is_same(decltype(dep_defined<int*>), const double));
static_assert(dep_defined<int*> == 1.5);

// Complete-class member body and in-class friend reading a static data member template that is the last member.
struct CompleteClassLastMember {
  static constexpr void ok() { static_assert(later_tmpl<int> == 1); }
  template <class T>
  static constexpr int later_tmpl = 1;
};

struct CompleteClassFriendLastMember {
  friend constexpr void check() { static_assert(later_tmpl<int> == 1); }
  template <class T>
  static constexpr int later_tmpl = 1;
};

// Member alias template and deferred decltype alias in partial specializations.
template <class T>
struct AliasBox {
  template <class U>
  using type = const double;
};
template <class T>
extern const int dep_alias;
template <class T>
constexpr typename AliasBox<T>::template type<T> dep_alias<T*> = 1.5;
static_assert(__is_same(decltype(dep_alias<int*>), const double));
static_assert(dep_alias<int*> == 1.5);

template <class T>
using DeclT = decltype(T{});
template <class T>
extern const int dep_declt;
template <class T>
constexpr DeclT<T> dep_declt<T*> = 1.5;
static_assert(__is_same(decltype(dep_declt<double*>), const double));
static_assert(dep_declt<double*> == 1.5);

template <bool>
struct BoolBox {};
template <class T>
constexpr bool AlwaysFalse = false;
template <class T>
struct AliasBoxBool {
  template <class U>
  using type = bool;
};
template <class T>
extern bool dep_bool;
template <class T>
extern typename AliasBoxBool<T>::template type<T> dep_bool<T*>;
template <class T>
using BoolConjunction = BoolBox<AlwaysFalse<T> && dep_bool<T>>;
static_assert(__is_same(BoolConjunction<int*>, BoolBox<false>));
