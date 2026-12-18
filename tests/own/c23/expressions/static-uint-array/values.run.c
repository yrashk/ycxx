// N3096 §§6.3.1.3, 6.5.2.1, 6.7.10. Positional values and an implicit tail.
typedef unsigned int Word;

unsigned int lookup(int index) {
    static const Word table[2 * 3] = {0u - 1u, 7 * 9, 1 ? 8 : 1 / 0, 11,};
    return table[index];
}

int main(void) {
    if (lookup(0) != ~0u) return 1;
    if (lookup(1) != 63 || lookup(2) != 8) return 2;
    if (lookup(3) != 11 || lookup(4) != 0 || lookup(5) != 0) return 3;
    return 0;
}
