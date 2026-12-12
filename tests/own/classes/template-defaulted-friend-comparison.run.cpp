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

template <class T>
struct FriendBox {
  T v;
  friend constexpr bool operator==(const FriendBox&, const FriendBox&) = default;
};

template <class T>
struct FriendOrd {
  T v;
  friend constexpr auto operator<=>(const FriendOrd&, const FriendOrd&) = default;
};

template <class A, class B>
struct Pair {
  A first;
  B second;
  friend constexpr bool operator==(const Pair&, const Pair&) = default;
};

template <class T>
struct Outer {
  struct Inner {
    T v;
    friend constexpr bool operator==(const Inner&, const Inner&) = default;
  };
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

struct LaterFriend {
  int x;
  friend constexpr bool operator==(const LaterFriend&, const LaterFriend&) = default;
};

struct LaterNs {
  int x;
};
constexpr bool operator==(const LaterNs& a, const LaterNs& b) { return a.x == b.x; }

template <class T>
concept eq_comparable = requires(const T& a, const T& b) { a == b; };

// Nested same-template defaulted friend before any inner specialization is instantiated.
static_assert(eq_comparable<FriendBox<FriendBox<int>>>);
static_assert(FriendBox<FriendBox<int>>{{1}} == FriendBox<FriendBox<int>>{{1}});
static_assert(FriendBox<FriendBox<int>>{{1}} != FriendBox<FriendBox<int>>{{2}});
static_assert(noexcept(FriendBox<FriendBox<int>>{{1}} == FriendBox<FriendBox<int>>{{2}}));

// 3-level nesting, FriendOrd, Pair (both sides), nested member class, and later types.
static_assert(FriendBox<FriendBox<FriendBox<int>>>{{{7}}} == FriendBox<FriendBox<FriendBox<int>>>{{{7}}});
static_assert(FriendBox<FriendBox<FriendBox<int>>>{{{7}}} != FriendBox<FriendBox<FriendBox<int>>>{{{8}}});
static_assert(noexcept(FriendBox<FriendBox<FriendBox<int>>>{{{7}}} == FriendBox<FriendBox<FriendBox<int>>>{{{8}}}));

static_assert((FriendOrd<FriendOrd<int>>{{1}} <=> FriendOrd<FriendOrd<int>>{{2}}) < 0);
static_assert(FriendOrd<FriendOrd<int>>{{1}} < FriendOrd<FriendOrd<int>>{{2}});
static_assert(FriendOrd<FriendOrd<int>>{{2}} > FriendOrd<FriendOrd<int>>{{1}});
static_assert(FriendOrd<FriendOrd<int>>{{2}} <= FriendOrd<FriendOrd<int>>{{2}});
static_assert(FriendOrd<FriendOrd<int>>{{2}} >= FriendOrd<FriendOrd<int>>{{2}});
static_assert(noexcept(FriendOrd<FriendOrd<int>>{{1}} <=> FriendOrd<FriendOrd<int>>{{2}}));
static_assert(noexcept(FriendOrd<FriendOrd<int>>{{1}} < FriendOrd<FriendOrd<int>>{{2}}));

static_assert(Pair<Pair<int, int>, int>{{1, 2}, 3} == Pair<Pair<int, int>, int>{{1, 2}, 3});
static_assert(Pair<Pair<int, int>, int>{{1, 2}, 3} != Pair<Pair<int, int>, int>{{1, 2}, 4});
static_assert(Pair<int, Pair<int, int>>{1, {2, 3}} == Pair<int, Pair<int, int>>{1, {2, 3}});
static_assert(Pair<int, Pair<int, int>>{1, {2, 3}} != Pair<int, Pair<int, int>>{1, {2, 4}});

static_assert(Outer<Outer<int>::Inner>::Inner{{5}} == Outer<Outer<int>::Inner>::Inner{{5}});
static_assert(Outer<Outer<int>::Inner>::Inner{{5}} != Outer<Outer<int>::Inner>::Inner{{6}});
static_assert(FriendBox<LaterFriend>{{5}} == FriendBox<LaterFriend>{{5}});
static_assert(FriendBox<LaterNs>{{6}} == FriendBox<LaterNs>{{6}});

static_assert(!noexcept(FriendBox<FriendBox<ThrowingEq>>{{{1}}} == FriendBox<FriendBox<ThrowingEq>>{{{2}}}));
static_assert(!noexcept(FriendOrd<FriendOrd<ThrowingOrd>>{{{1}}} <=> FriendOrd<FriendOrd<ThrowingOrd>>{{{2}}}));
static_assert(!eq_comparable<FriendBox<NoEq>>);
static_assert(!eq_comparable<FriendBox<FriendBox<NoEq>>>);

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

  FriendBox<FriendBox<int>> fb1{{10}}, fb2{{10}}, fb3{{11}};
  if (!(fb1 == fb2) || !(fb1 != fb3)) return 8;

  FriendBox<FriendBox<FriendBox<int>>> fb3a{{{3}}}, fb3b{{{3}}}, fb3c{{{4}}};
  if (!(fb3a == fb3b) || !(fb3a != fb3c)) return 9;

  FriendOrd<FriendOrd<int>> fo1{{1}}, fo2{{2}};
  if (!(fo1 < fo2) || !(fo2 > fo1) || !(fo1 <= fo1) || !(fo2 >= fo2) || !((fo1 <=> FriendOrd<FriendOrd<int>>{{1}}) == 0))
    return 10;

  Pair<Pair<int, int>, int> pp1{{1, 2}, 3}, pp2{{1, 2}, 3}, pp3{{1, 2}, 4};
  Pair<int, Pair<int, int>> pq1{1, {2, 3}}, pq2{1, {2, 4}};
  if (!(pp1 == pp2) || !(pp1 != pp3) || !(pq1 != pq2)) return 11;

  Outer<Outer<int>::Inner>::Inner oi1{{5}}, oi2{{5}}, oi3{{6}};
  if (!(oi1 == oi2) || !(oi1 != oi3)) return 12;

  FriendBox<FriendBox<ThrowingEq>> ft1{{{9}}}, ft2{{{9}}}, ft3{{{10}}};
  if (!(ft1 == ft2) || !(ft1 != ft3)) return 13;

  return 0;
}
