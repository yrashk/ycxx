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

// Dependent member type in undefined variable template declaration.
template <class T>
struct Box {
  using type = const T;
};
template <class T>
extern typename Box<T>::type boxed;
static_assert(&boxed<int> != nullptr);
static_assert(__is_same(decltype(&boxed<int>), const int*));
