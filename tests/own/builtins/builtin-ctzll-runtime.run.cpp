// REQUIRES: run
// High bits survive the conversion and the operand is evaluated once.
volatile unsigned long long ctzll_input = 1ULL << 40;

int main() {
    unsigned long long value = ctzll_input;
    int count = __builtin_ctzll(value++);
    if (count != 40 || value != (1ULL << 40) + 1) return 1;
    return __builtin_ctzll(value << 63) == 63 ? 0 : 2;
}
