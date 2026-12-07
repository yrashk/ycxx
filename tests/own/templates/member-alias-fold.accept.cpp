// [temp.alias], [temp.arg.nontype], [expr.prim.fold]: substitute the alias before evaluating its fold.
template<bool B> struct Result {};

template<class T, class Expected> concept Matches = __is_same(T, Expected);

struct Concrete {
  template<bool... Values> using All = Result<(Values && ...)>;
};

template<class Outer>
struct Owner {
  using Expected = Outer;
  template<class... Ts>
  using Select = Result<(Matches<Ts, Expected> && ...) && sizeof...(Ts) != 0>;
};

static_assert(__is_same(Concrete::All<true, true>, Result<true>));
static_assert(__is_same(Concrete::All<>, Result<true>));
static_assert(__is_same(Concrete::All<true, false>, Result<false>));
static_assert(__is_same(Owner<int>::Select<int, int>, Result<true>));
static_assert(__is_same(Owner<int>::Select<int, long>, Result<false>));
static_assert(__is_same(Owner<int>::Select<>, Result<false>));
static_assert(__is_same(Owner<long>::Select<long>, Result<true>));
