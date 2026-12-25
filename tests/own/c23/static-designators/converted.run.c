// N3096 6.3.1.2-3 and 6.7.10. Convert the selected values and zero-fill gaps.
static const unsigned int masks[] = {[(unsigned char)2] = -1, [0] = 6};
static const bool flags[4] = {[1] = 256, 0, -2};

int main(void) {
    if (sizeof masks != 3 * sizeof(unsigned int)) return 1;
    if (masks[0] != 6 || masks[1] || masks[2] != ~0u) return 2;
    return flags[0] || !flags[1] || flags[2] || !flags[3];
}
