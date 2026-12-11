// CHECKS: equal three-way-unsatisfied pack two-constraints adl-before-declaration requires-clauses
#include "../coverage-checks.h"
// [temp.friend]/1, [temp.over.link]/6, [temp.constr.decl]/3 (#1765): a class template befriends a
// namespace's function template whose head has a type-constraint. Each specialization's
// declaration names the namespace's template, whose head is at depth 0, so the private members
// are accessible to it, ADL finds it through the class, and its constraints decide viability.
// The shape is libycxx's queue (ycxx/core/queue.hpp).
using Coverage = ycxx_test::Checks<6>;

template <class T>
concept Small = sizeof(T) <= 4;
template <class T>
concept Ordered = requires(const T& a) { a < a; };
template <class T, class U>
concept Converts = requires(T t) { static_cast<U>(t); };

template <class T, class C>
class Q;
template <class T, class C>
constexpr bool operator==(const Q<T, C>&, const Q<T, C>&);
template <class T, Ordered C>
constexpr int operator<=>(const Q<T, C>&, const Q<T, C>&);

template <class T, class C>
class Q {
    C c;

public:
    constexpr explicit Q(C v) : c(v) {}
    template <class T1, class C1>
    friend constexpr bool operator==(const Q<T1, C1>&, const Q<T1, C1>&);
    template <class T1, Ordered C1>
    friend constexpr int operator<=>(const Q<T1, C1>&, const Q<T1, C1>&);
};

template <class T, class C>
constexpr bool operator==(const Q<T, C>& a, const Q<T, C>& b) { return a.c == b.c; }
template <class T, Ordered C>
constexpr int operator<=>(const Q<T, C>& a, const Q<T, C>& b) { return a.c < b.c ? -1 : b.c < a.c ? 1 : 0; }

struct Unordered {
    int v;
    constexpr bool operator==(const Unordered&) const = default;
};
template <class X>
concept HasSpaceship = requires(X a) { a <=> a; };
static_assert(HasSpaceship<Q<int, int>> && !HasSpaceship<Q<int, Unordered>>);
static_assert((Q<int, int>(1) <=> Q<int, int>(2)) < 0);

template <class T>
class M {
    T x = 3;
    template <Small... Us>
    friend int sum(const M<Us>&...);
    template <class A, Converts<A> B>
    friend int add(A, const M<B>&);
    template <class U>
        requires Small<U>
    friend int head(const M<U>&);
    template <class U>
    friend int trailing(const M<U>&)
        requires Converts<U, long>;
};

template <Small... Us>
int sum(const M<Us>&... ms) { return (0 + ... + ms.x); }
template <class A, Converts<A> B>
int add(A a, const M<B>& m) { return int(a) + m.x; }
template <class U>
    requires Small<U>
int head(const M<U>& m) { return m.x + 2; }
template <class U>
int trailing(const M<U>& m)
    requires Converts<U, long>
{
    return m.x + 3;
}

// Found through E<int> before the namespace declares it.
template <class T>
class E {
    T x = 3;
    template <Small U>
    friend int early(const E<U>&);
};
int use_early() { return early(E<int>{}); }
template <Small U>
int early(const E<U>& e) { return e.x + 1; }

struct Big {
    long a, b;
};
template <class X>
concept CanHead = requires(X x) { head(x); };
template <class X>
concept CanTrailing = requires(X x) { trailing(x); };
template <class X>
concept CanSum = requires(X x) { sum(x, x); };
static_assert(CanHead<M<int>> && !CanHead<M<double>>);
static_assert(CanTrailing<M<short>> && !CanTrailing<M<Big>>);
static_assert(CanSum<M<char>> && !CanSum<M<Big>>);

static int exercise(Coverage& checks) {
    checks.fail_if("equal", !(Q<int, int>(1) == Q<int, int>(1)) || Q<int, int>(1) == Q<int, int>(2));
    checks.fail_if("three-way-unsatisfied", !(Q<int, Unordered>(Unordered{1}) == Q<int, Unordered>(Unordered{1})) ||
                                                (Q<int, int>(3) <=> Q<int, int>(2)) != 1);
    checks.fail_if("pack", sum(M<int>{}, M<char>{}, M<short>{}) != 9);
    checks.fail_if("two-constraints", add(4L, M<int>{}) != 7);
    checks.fail_if("adl-before-declaration", use_early() != 4);
    checks.fail_if("requires-clauses", head(M<int>{}) != 5 || trailing(M<short>{}) != 6);
    return 0;
}

int main() {
    Coverage checks;
    const int status = exercise(checks);
    checks.report();
    return status ? status : (checks.passed() ? 0 : 1);
}
