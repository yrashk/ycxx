// N3096 6.6 and 6.7.10. Follow the highest designated slot with a positional one.
static const int low = -3;
static const int high = 42;
const int *const table[] = {[2] = &high, &low, [0] = 0};

int main(void) {
    if (sizeof table != 4 * sizeof(const int *)) return 1;
    if (table[0] || table[1]) return 2;
    return *table[2] != 42 || *table[3] != -3;
}
