// #295, [class.compare.default]/3, [except.spec]: a class template specialization's defaulted
// comparison is constexpr, and noexcept when its subobject comparisons are. A specialization
// whose member has no `==` has a deleted `==` ([class.eq]/2) without making the template invalid.
#include "../three-way-comparison/inputs/compare.hpp"

template <class T> struct Pair {
  T first;
  T second;
  bool operator==(const Pair&) const = default;
  auto operator<=>(const Pair&) const = default;
};
static_assert(Pair<int>{1, 2} == Pair<int>{1, 2});
static_assert(Pair<int>{1, 2} < Pair<int>{1, 3});
static_assert(noexcept(Pair<int>{} == Pair<int>{}));

struct Throwing {
  int v;
  friend bool operator==(const Throwing&, const Throwing&) { return true; }
};
static_assert(!noexcept(Pair<Throwing>{} == Pair<Throwing>{}));

struct NoEq {};
template <class T> concept equality_comparable_ = requires(const T& a) { a == a; };
static_assert(equality_comparable_<Pair<int>>);
static_assert(!equality_comparable_<Pair<NoEq>>);

template <class T> struct Outer {
  struct Inner {
    T v;
    friend constexpr bool operator==(const Inner&, const Inner&) = default;
  };
};
static_assert(Outer<int>::Inner{3} == Outer<int>::Inner{3});
static_assert(Outer<int>::Inner{3} != Outer<int>::Inner{4});
