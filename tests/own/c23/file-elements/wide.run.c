// N3096 6.2.5 and 6.7.10. Native targets use 64 bits for both ranks.
typedef unsigned long long Mask;
static long steps[] = {-4294967297L, 9};
unsigned long sums[2] = {-1};
long long deltas[2] = {};
static Mask masks[] = {8589934593ULL, 0};

int main(void) {
    if (sizeof steps != 16 || sizeof masks != 16) return 1;
    if (steps[0] != -4294967297L || steps[1] != 9) return 2;
    if (sums[0] != ~0UL || sums[1] || deltas[0] || deltas[1]) return 3;
    if (masks[0] != 8589934593ULL || masks[1]) return 4;
    deltas[1] = steps[0];
    sums[1] = masks[0];
    steps[0] = -1;
    masks[0] = 3;
    if (deltas[1] != -4294967297LL || sums[1] != 8589934593UL) return 5;
    return steps[0] != -1 || masks[0] != 3;
}
