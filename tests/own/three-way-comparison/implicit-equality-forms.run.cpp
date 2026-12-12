// CHECKS: member-runtime friend-template-runtime nested-member derived-runtime user-subobject
#include "../coverage-checks.h"
// [class.compare.default]/5: the `==` a defaulted `<=>` declares has the `<=>`'s parameters,
// qualifiers, access and friendship, returns `bool`, and is defined as defaulted ([class.eq]);
// a member or friend named `operator==` in the member-specification suppresses it. Its
// exception specification is implicit ([except.spec]): here non-throwing unless a subobject's
// `==` is potentially-throwing.
#include "inputs/compare.hpp"

template<class T> concept equality_comparable = requires(T a) { a == a; };

struct Version {
    int major, minor;
    auto operator<=>(const Version&) const = default;
};
static_assert(Version{1, 2} == Version{1, 2} && Version{1, 2} != Version{1, 3});
static_assert(Version{1, 2}.operator==(Version{1, 2}));
static_assert(noexcept(Version{} == Version{}) && __is_same(decltype(Version{} == Version{}), bool));

// A subobject's `==` is the user's own: potentially-throwing, and not usable in constant
// expressions when it is not constexpr.
struct Inner {
    int v;
    constexpr bool operator==(const Inner& o) const { return v == o.v; }
    constexpr std::strong_ordering operator<=>(const Inner& o) const { return v <=> o.v; }
};
struct Outer {
    Inner i;
    int k;
    auto operator<=>(const Outer&) const = default;
};
static_assert(Outer{{1}, 2} == Outer{{1}, 2} && Outer{{1}, 2} != Outer{{2}, 2});
static_assert(!noexcept(Outer{} == Outer{}));
struct Runtime {
    int v;
    bool operator==(const Runtime& o) const { return v == o.v; }
    auto operator<=>(const Runtime& o) const { return v <=> o.v; }
};
struct HoldsRuntime {
    Runtime r;
    auto operator<=>(const HoldsRuntime&) const = default;
};

// A declared `operator==`, member or friend, suppresses the implicit one.
struct OwnMember {
    int v;
    auto operator<=>(const OwnMember&) const = default;
    bool operator==(int) const { return true; }
};
struct OwnFriend {
    int v;
    auto operator<=>(const OwnFriend&) const = default;
    friend bool operator==(const OwnFriend&, int);
};
static_assert(!equality_comparable<OwnMember> && !equality_comparable<OwnFriend>);

// Declared even when the `<=>` is deleted, and deleted itself when the class has a reference member.
struct NoSpaceship {
    int v;
    bool operator==(const NoSpaceship&) const = default;
};
struct HoldsNoSpaceship {
    NoSpaceship m;
    auto operator<=>(const HoldsNoSpaceship&) const = default;
};
static_assert(HoldsNoSpaceship{{1}} == HoldsNoSpaceship{{1}});
struct Reference {
    int& r;
    auto operator<=>(const Reference&) const = default;
};
static_assert(!equality_comparable<Reference>);

// The `<=>`'s access.
class Private {
    int v = 0;
    auto operator<=>(const Private&) const = default;

public:
    static constexpr bool same() { return Private{} == Private{}; }
};
static_assert(Private::same() && !equality_comparable<Private>);

// Friends, found by argument-dependent lookup, and class templates.
namespace n {
struct F {
    int v;
    friend constexpr auto operator<=>(const F&, const F&) = default;
};
template<class T> struct G {
    T v;
    friend constexpr auto operator<=>(G, G) = default;
};
}  // namespace n
static_assert(n::F{1} == n::F{1} && n::F{1} != n::F{2});
static_assert(n::G<int>{1} == n::G<int>{1} && n::G<int>{1} != n::G<int>{2});
template<class T> struct Box {
    T v;
    auto operator<=>(const Box&) const = default;
};
static_assert(Box<int>{1} == Box<int>{1} && Box<int>{1} != Box<int>{2});

// A nested class's, used in its enclosing class, and a base's, used by a derived class's.
struct Enclosing {
    struct Nested {
        int a;
        auto operator<=>(const Nested&) const = default;
    };
    Nested n;
    bool same(const Enclosing& o) const { return n == o.n; }
};
struct Base {
    int b;
    auto operator<=>(const Base&) const = default;
};
struct Derived : Base {
    int d;
    auto operator<=>(const Derived&) const = default;
};
static_assert(Derived{{1}, 2} == Derived{{1}, 2} && Derived{{1}, 2} != Derived{{0}, 2});

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks, int one) {
    Version a{1, one}, b{1, one + 1};
    checks.check("member-runtime", bool(a != b && a == Version{1, 1}));
    n::G<long> g{one};
    checks.check("friend-template-runtime", bool(g == n::G<long>{1} && g != n::G<long>{2}));
    checks.check("nested-member", bool(Enclosing{{one}}.same(Enclosing{{1}})));
    Derived d{{one}, 2};
    checks.check("derived-runtime", bool(d == Derived{{1}, 2} && d != Derived{{1}, 3}));
    HoldsRuntime x{{one}}, y{{one + 1}};
    checks.check("user-subobject", bool(x != y && !(x == y) && x == x));
    return 0;
}

int main(int argc, char**) {
  Coverage checks;
  const int status = exercise(checks, argc);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
