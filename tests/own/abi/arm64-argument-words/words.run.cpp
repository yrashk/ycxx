// #4637 [expr.call], AAPCS64 §6.8. Pair takes two words, placing
// the signed short in word 33 even though it is source argument 32.
// PEER: words-peer.cpp
// CHECKS: direct-out indirect-out direct-in indirect-in
// EXIT: 0
#include "../../coverage-checks.h"
#include "words.h"

bool main_receive(WORD_PARAMS) { return WORDS_MATCH; }
bool main_indirect(Receiver receive) { return receive(WORD_ARGS); }

int main() {
    ycxx_test::Checks<4> checks;
    checks.check("direct-out", peer_receive(WORD_ARGS));
    checks.check("indirect-out", peer_send_pointer());
    checks.check("direct-in", peer_direct());
    checks.check("indirect-in", peer_indirect(main_receive));
    checks.report();
    return checks.passed() ? 0 : 1;
}
