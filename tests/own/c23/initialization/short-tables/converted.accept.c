// N3220 §§6.3.1.3, 6.5.4.3, 6.7.11p12. On the target 16-bit shorts
// these become 65535, 65535, 1, 0 and 2 after unary arithmetic.
static const unsigned short table[5] = {-1, -1U, -18446744073709551615ULL, 65536, +2LL};
