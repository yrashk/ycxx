// [class.compare.default]/1: a defaulted comparison operator function is implicitly defined when
// it is odr-used or needed for constant evaluation. A nested class is complete at its closing
// brace, so its defaulted comparisons can be used in the enclosing class's later member
// declarations, before the enclosing class is complete ([class.mem.general]/8).
#include "inputs/compare.hpp"

template<class A, class B> constexpr bool same = false;
template<class A> constexpr bool same<A, A> = true;

struct O {
    struct P {
        int x;
        bool operator==(const P&) const = default;
    };
    static constexpr bool eq = P{1} == P{1};
    static constexpr bool ne = P{1} != P{2};
    static_assert(eq && ne);
};

struct Q {
    struct P {
        int x;
        auto operator<=>(const P&) const = default;
    };
    using R = decltype(P{1} <=> P{1});
    static_assert(same<R, std::strong_ordering>);
    static constexpr bool less = P{1} < P{2};
    static_assert(less);
};

struct F {
    struct P {
        int x;
        friend constexpr bool operator==(const P&, const P&) = default;
    };
    static_assert(P{3} == P{3});
};
