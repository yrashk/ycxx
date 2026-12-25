// N3096 6.2.4, 6.6 and 6.7.10. A static local retains changes across calls.
static int step(void) {
    char width[2];
    static short slots[] = {[sizeof width] = 9, 12, [0] = -3};
    if (sizeof slots != 4 * sizeof(short)) return -1;
    if (slots[0] != -3 || slots[1] || slots[3] != 12) return -2;
    return slots[2]++;
}

int main(void) {
    if (step() != 9) return 1;
    return step() != 10;
}
