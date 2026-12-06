// [class.compare.default]: defaulted friend and member operator== / operator<=> in class
// templates and nested classes of class templates (#295), including rewritten !=, distinct
// specializations, implicit noexcept propagation, and deleted defaulted comparisons.
#include <compare>

template <class T>
struct Dist {
  struct param_type {
    T a;
    T b;
    friend bool operator==(const param_type&, const param_type&) = default;
  };
  param_type p;
  friend bool operator==(const Dist&, const Dist&) = default;
};

template <class T>
struct MemberBox {
  T v;
  constexpr bool operator==(const MemberBox&) const = default;
};

template <class T>
struct MemberOrd {
  T v;
  constexpr auto operator<=>(const MemberOrd&) const = default;
};

struct ThrowingEq {
  int x;
  bool operator==(const ThrowingEq& o) const noexcept(false) { return x == o.x; }
};

struct ThrowingOrd {
  int x;
  std::strong_ordering operator<=>(const ThrowingOrd& o) const noexcept(false) { return x <=> o.x; }
};

struct NoEq {
  int x;
};

template <class T>
concept eq_comparable = requires(const T& a, const T& b) { a == b; };

static_assert(eq_comparable<Dist<int>::param_type>);
static_assert(eq_comparable<Dist<double>::param_type>);
static_assert(eq_comparable<Dist<int>>);
static_assert(!eq_comparable<Dist<NoEq>::param_type>);
static_assert(!eq_comparable<Dist<NoEq>>);
static_assert(eq_comparable<MemberBox<int>>);
static_assert(eq_comparable<MemberBox<MemberBox<int>>>);
static_assert(!eq_comparable<MemberBox<NoEq>>);

static_assert(noexcept(MemberBox<int>{1} == MemberBox<int>{2}));
static_assert(noexcept(MemberBox<MemberBox<int>>{{1}} == MemberBox<MemberBox<int>>{{2}}));
static_assert(!noexcept(MemberBox<ThrowingEq>{{1}} == MemberBox<ThrowingEq>{{2}}));
static_assert(noexcept(Dist<int>::param_type{1, 2} == Dist<int>::param_type{1, 2}));
static_assert(noexcept(Dist<int>{{1, 2}} == Dist<int>{{1, 2}}));
static_assert(noexcept(MemberOrd<int>{1} <=> MemberOrd<int>{2}));
static_assert(noexcept(MemberOrd<int>{1} < MemberOrd<int>{2}));
static_assert(noexcept(MemberOrd<MemberOrd<int>>{{1}} <=> MemberOrd<MemberOrd<int>>{{2}}));
static_assert(!noexcept(MemberOrd<ThrowingOrd>{{1}} <=> MemberOrd<ThrowingOrd>{{2}}));

static_assert(Dist<int>::param_type{1, 2} == Dist<int>::param_type{1, 2});
static_assert(Dist<int>::param_type{1, 2} != Dist<int>::param_type{1, 3});
static_assert(Dist<double>::param_type{1.5, 2.5} == Dist<double>::param_type{1.5, 2.5});
static_assert(Dist<int>{{3, 4}} == Dist<int>{{3, 4}});
static_assert(Dist<int>{{3, 4}} != Dist<int>{{3, 5}});
static_assert(MemberBox<int>{9} == MemberBox<int>{9});
static_assert(MemberBox<int>{9} != MemberBox<int>{8});
static_assert(MemberBox<MemberBox<int>>{{9}} == MemberBox<MemberBox<int>>{{9}});
static_assert(MemberBox<MemberBox<int>>{{9}} != MemberBox<MemberBox<int>>{{8}});
static_assert((MemberOrd<int>{1} <=> MemberOrd<int>{2}) < 0);
static_assert((MemberOrd<int>{2} <=> MemberOrd<int>{2}) == 0);
static_assert(MemberOrd<int>{3} > MemberOrd<int>{2});
static_assert(MemberOrd<MemberOrd<int>>{{1}} < MemberOrd<MemberOrd<int>>{{2}});

int main() {
  Dist<int>::param_type p1{10, 20};
  Dist<int>::param_type p2{10, 20};
  Dist<int>::param_type p3{10, 21};
  if (!(p1 == p2) || (p1 != p2)) return 1;
  if ((p1 == p3) || !(p1 != p3)) return 2;

  Dist<double>::param_type d1{1.25, 2.5};
  Dist<double>::param_type d2{1.25, 2.5};
  Dist<double>::param_type d3{1.25, 3.5};
  if (!(d1 == d2) || (d1 == d3) || !(d1 != d3)) return 3;

  Dist<int> a{p1};
  Dist<int> b{p2};
  Dist<int> c{p3};
  if (!(a == b) || (a == c) || !(a != c)) return 4;

  MemberBox<int> m1{42};
  MemberBox<int> m2{42};
  MemberBox<int> m3{43};
  if (!(m1 == m2) || !(m1 != m3)) return 5;

  MemberBox<MemberBox<int>> nm1{m1};
  MemberBox<MemberBox<int>> nm2{m2};
  MemberBox<MemberBox<int>> nm3{m3};
  if (!(nm1 == nm2) || !(nm1 != nm3)) return 6;

  MemberOrd<int> o1{10};
  MemberOrd<int> o2{20};
  if (!(o1 < o2) || !(o2 > o1) || !((o1 <=> MemberOrd<int>{10}) == 0)) return 7;

  return 0;
}
