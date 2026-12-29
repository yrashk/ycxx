// #4629 [expr.call], [stmt.return], [class.copy.ctor]. Check each member
// across a translation unit boundary. The 4- and 12-byte records end in
// half a register, while the 8- and 16-byte controls fill every register.
// PEER: loads-peer.cpp
// CHECKS: arg-4 arg-8 arg-12 arg-16 result-4 result-8 result-12 result-16
// EXIT: 0
#include "../../coverage-checks.h"
#include "records.h"

Four read_four(const Four* p) { return *p; }
Eight read_eight(const Eight* p) { return *p; }
Twelve read_twelve(const Twelve* p) { return *p; }
Sixteen read_sixteen(const Sixteen* p) { return *p; }

int main() {
    Four a{0x813579bdu};
    Eight b{0x12345678u, 0x90abcdefu};
    Twelve c{0x21436587u, 0x09badcfeu, 0xf1e2d3c4u};
    Sixteen d{0x31415926u, 0x53589793u, 0x23846264u, 0x95358979u};

    ycxx_test::Checks<8> checks;
    checks.check("arg-4", peer_arg(a));
    checks.check("arg-8", peer_arg(b));
    checks.check("arg-12", peer_arg(c));
    checks.check("arg-16", peer_arg(d));
    checks.check("result-4", peer_result_four());
    checks.check("result-8", peer_result_eight());
    checks.check("result-12", peer_result_twelve());
    checks.check("result-16", peer_result_sixteen());
    checks.report();
    return checks.passed() ? 0 : 1;
}
