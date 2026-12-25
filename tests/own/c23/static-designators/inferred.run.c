// N3096 6.6 and 6.7.10. A positional successor sets the greatest index.
int table[] = {[1u + 2u] = 13, 17, [0] = 5, 7,};

int main(void) {
    if (sizeof table != 5 * sizeof(int)) return 1;
    if (table[0] != 5 || table[1] != 7 || table[2]) return 2;
    return table[3] != 13 || table[4] != 17;
}
