// CHECKS: extension-value extension-type extension-lvalue extension-xvalue extension-precedence

#include "../coverage-checks.h"

template<class Left, class Right>
struct same_type {
    static constexpr bool value = false;
};

template<class Type>
struct same_type<Type, Type> {
    static constexpr bool value = true;
};

int category(int&) noexcept {
    return 1;
}

int category(int&&) noexcept {
    return 2;
}

int main() {
    ycxx_test::Checks<5> checks;
    constexpr int constant = __extension__ 17;
    int evaluations = 0;
    int effect = __extension__ ++evaluations;
    checks.check("extension-value", constant == 17 && effect == 1 && evaluations == 1);

    using extended_type = decltype(__extension__ static_cast<long>(3));
    checks.check("extension-type", same_type<extended_type, long>::value);

    int value = 11;
    int& alias = (__extension__ (value));
    (__extension__ (value)) = 23;
    int lvalue_category = category(__extension__ (value));
    checks.check("extension-lvalue", &alias == &value && alias == 23 && lvalue_category == 1 &&
                 same_type<decltype(__extension__ (value)), int&>::value);

    int xvalue_category = category(__extension__ static_cast<int&&>(value));
    checks.check("extension-xvalue", xvalue_category == 2 &&
                 same_type<decltype(__extension__ static_cast<int&&>(value)), int&&>::value);

    int product_plus = 5 * __extension__ 2 + 3;
    int grouped = 5 * __extension__ (2 + 3);
    checks.check("extension-precedence", product_plus == 13 && grouped == 25);
    checks.report();
    return checks.passed() ? 0 : 1;
}
