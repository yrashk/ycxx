// CHECKS: nested-namespace-unary nested-namespace-assignment outer-friend-unary outer-friend-assignment
// CHECKS: nested-class-unary nested-class-increment nested-enum ordinary-namespace-overload unrelated-lookup
// CHECKS: local-dereference local-remainder
#include "../coverage-checks.h"
using Coverage = ycxx_test::Checks<11>;

// #1178, [basic.lookup.argdep], [over.match.oper]/3: friends in nested, inline and unnamed
// namespaces are found from anywhere, beside an unrelated operator ordinary lookup finds.
// EXIT: 0
namespace outer {
namespace inner {
struct A {
    friend int operator~(const A&) { return 1; }
    friend int operator+=(A&, int) { return 2; }
};
}
inline namespace v1 {
struct B {
    friend int operator!(const B&) { return 3; }
    friend int operator+=(B&, const inner::A&) { return 4; }
};
}
struct Nest {
    struct In {
        enum E { e };
    };
    // Nest is associated with In (a member of Nest), not with In::E.
    friend int operator+(const In&) { return 5; }
    friend int operator++(In&) { return 6; }
    friend int operator+(In::E) { return 7; }
};
int operator~(const B&) { return 8; }
}
namespace {
struct Local {
    friend int operator*(const Local&) { return 9; }
    friend int operator%=(Local&, Local) { return 10; }
};
}
namespace user {
struct Unrelated {};
int operator~(Unrelated) { return 20; }
int operator!(Unrelated) { return 21; }
void operator+=(Unrelated&, int) {}
using X = outer::inner::A;
void f(Coverage& checks) {
    X a;
    outer::B b;
    outer::Nest::In in;
    checks.check("nested-namespace-unary", ~a == 1);
    checks.check("nested-namespace-assignment", (a += 1) == 2);
    checks.check("outer-friend-unary", !b == 3);
    checks.check("outer-friend-assignment", (b += a) == 4);
    checks.check("nested-class-unary", +in == 5);
    checks.check("nested-class-increment", ++in == 6);
    checks.check("nested-enum", +outer::Nest::In::e == 0);
    checks.check("ordinary-namespace-overload", ~b == 8);
    checks.check("unrelated-lookup", ~Unrelated{} == 20 && !Unrelated{} == 21);
    Local l;
    checks.check("local-dereference", *l == 9);
    checks.check("local-remainder", (l %= l) == 10);
}
}

int main() {
    Coverage checks;
    user::f(checks);
    checks.report();
    return checks.passed() ? 0 : 1;
}
