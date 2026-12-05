// #295, [class.compare.default], [temp.inst]/3: defaulted `operator==` and `operator<=>` in class
// templates, as members and hidden friends, and in a nested class of a class template (the shape
// of libycxx's <random> distributions' `param_type`). Each specialization compares its own
// members; `!=` and the relational operators are rewritten from them ([over.match.oper]).
#include "../three-way-comparison/inputs/compare.hpp"

template <class T> struct Member {
  T a;
  int b;
  bool operator==(const Member&) const = default;
};

template <class T> struct Spaceship {
  T a;
  T b;
  auto operator<=>(const Spaceship&) const = default;
  bool operator==(const Spaceship&) const = default;
};

template <class T> struct Distribution {
  struct param_type {
    T lo, hi;
    friend bool operator==(const param_type&, const param_type&) = default;
  };
  param_type p;
};

template <class T> struct Friend {
  T v;
  friend constexpr auto operator<=>(Friend, Friend) noexcept = default;
  friend constexpr bool operator==(Friend, Friend) noexcept = default;
};

int main() {
  if (!(Member<int>{1, 2} == Member<int>{1, 2}) || Member<int>{1, 2} != Member<int>{1, 2}) return 1;
  if (Member<double>{1.5, 2} == Member<double>{1.5, 3}) return 2;
  if (!(Spaceship<int>{1, 2} < Spaceship<int>{1, 3}) || Spaceship<int>{2, 0} <= Spaceship<int>{1, 9}) return 3;
  if (!(Spaceship<long>{4, 4} == Spaceship<long>{4, 4}) || Spaceship<long>{4, 4} != Spaceship<long>{4, 4}) return 4;
  Distribution<int>::param_type p{0, 9}, q{0, 9}, r{1, 9};
  if (!(p == q) || p == r || !(p != r)) return 5;
  Distribution<unsigned>::param_type u{3, 4};
  if (!(u == Distribution<unsigned>::param_type{3, 4})) return 6;
  if (!(Friend<char>{'a'} < Friend<char>{'b'}) || Friend<char>{'a'} != Friend<char>{'a'}) return 7;
  return 0;
}
