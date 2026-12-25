// CHECKS: type-constraint pack
#include "../coverage-checks.h"
// #1765: a call through ADL to a function template a class template befriends, with a
// type-constraint in its head, names the namespace's template's specialization, which a Clang
// object defines: its symbol has the constrained parameters' `Tk` prefixes (Itanium C++ ABI
// §5.1.5.7), as the namespace declaration's has them. A type-constraint with template arguments
// is left out: Clang numbers its substitutions differently (#3728).
// PEER: friend-template-declaration-abi-peer.cpp
#include "friend-template-declaration-abi-peer.h"
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("type-constraint", get(M<int>{}) != 3);
    checks.fail_if("pack", sum(M<int>{}, M<char>{}) != 6);
    return 0;
}

int main() {
    Coverage checks;
    const int status = exercise(checks);
    checks.report();
    return status ? status : (checks.passed() ? 0 : 1);
}
