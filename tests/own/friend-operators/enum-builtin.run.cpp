// CHECKS: i-value-7 i-value-c i-value-r i-value-5 e p-value f-value
#include "../coverage-checks.h"
// #1178, [over.match.oper]/3, [over.built]: which built-in or friend operator an unscoped member
// enumeration's operand selects.
// EXIT: 0
struct C {
    enum E : unsigned { a = 1, b = 2 };
    enum F { x = 1, y = 2 };
    int v;
    constexpr C(E e) : v(e) {}
    constexpr C(F f) : v(f) {}
    friend constexpr char operator~(E e) { return 'e'; }  // exact match beats the promotion
    // With no operand of class type, a candidate needs a parameter of the operand's enumeration
    // type: these are not candidates for F, and the built-in operators apply.
    friend constexpr char operator~(const C&) { return 'c'; }
    friend constexpr char operator+(C) { return 'c'; }
    friend constexpr char operator+(const E&) { return 'r'; }
    friend constexpr char operator!(C) { return 'c'; }
    friend constexpr char operator+=(int&, C) { return 'c'; }
    friend constexpr char operator-=(int&, const E&) { return 'r'; }
    friend constexpr char operator|=(E&, unsigned) { return 'u'; }
    friend constexpr char operator&(E, E) { return 'b'; }
    friend constexpr char operator*(E, E) { return 'b'; }
};

using Coverage = ycxx_test::Checks<7>;

constexpr int check(Coverage* checks = nullptr) {
    static_assert(__is_same(decltype(~C::a), char) && ~C::a == 'e');
    static_assert(!__is_same(decltype(~C::x), char) && ~C::x != 'c');
    static_assert(~C(C::a) == 'c');
    static_assert(+C::a == 'r' && +C::b == 'r');
    static_assert(!__is_same(decltype(+C::x), char) && +C::y == 2);
    static_assert(__is_same(decltype(!C::x), bool) && __is_same(decltype(!C::a), bool));
    int i = 5;
    if (Coverage::fail_if(checks, "i-value-7", bool((i += C::y) != 7 || i != 7)) && !checks) return 1;   // built-in
    if (Coverage::fail_if(checks, "i-value-c", bool((i += C(C::y)) != 'c' || i != 7)) && !checks) return 2;
    if (Coverage::fail_if(checks, "i-value-r", bool((i -= C::b) != 'r' || i != 7)) && !checks) return 3;
    if (Coverage::fail_if(checks, "i-value-5", bool((i -= C::y) != 5)) && !checks) return 4;             // built-in
    C::E e = C::a;
    if (Coverage::fail_if(checks, "e", bool((e |= 4u) != 'u' || (e |= C::b) != 'u')) && !checks) return 5;
    // Binary friends do not affect the unary operators.
    C::E* p = &e;
    if (Coverage::fail_if(checks, "p-value", bool(*p != C::a)) && !checks) return 6;
    C::F f = C::x;
    const int final_status = *&f == C::x ? 0 : 7;
    Coverage::fail_if(checks, "f-value", final_status != 0);
    return final_status;
}
static_assert(check() == 0);

int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
