// N3096 6.6 and 6.7.6.2. Evaluate wide intermediates before checking the bound.
int main(void) {
    unsigned int data[(1ULL << 34) / (1ULL << 32)] = {[3] = 42};
    int tail[-2LL + 5LL] = {};
    if (sizeof data != 4 * sizeof(unsigned int)) return 1;
    if (sizeof tail != 3 * sizeof(int)) return 2;
    return data[0] != 0 || data[3] != 42 || tail[2] != 0;
}
