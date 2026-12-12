// [temp.mem], [temp.spec.partial]: a member template has its own partial specializations.
template<class T> struct Result { static constexpr int value = 0; };

struct Concrete {
  template<class T> struct Result { static constexpr int value = 1; };
  template<class T> struct Result<T*> { static constexpr int value = 42; };
};

template<class Outer>
struct Holder {
  template<class Family, class T> struct Result { static constexpr int value = 1; };
  template<class T> struct Result<Outer, T*> {
    static constexpr int value = __is_same(Outer, int) ? 42 : 43;
  };
};

static_assert(Result<int*>::value == 0);
static_assert(Concrete::Result<int>::value == 1);
static_assert(Concrete::Result<int*>::value == 42);
static_assert(Holder<int>::Result<int, int*>::value == 42);
static_assert(Holder<long>::Result<int, int*>::value == 1);
static_assert(Holder<long>::Result<long, int*>::value == 43);
