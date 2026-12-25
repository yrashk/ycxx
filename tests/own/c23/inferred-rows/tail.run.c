// N3096 6.7.10. A final scalar starts a partial row after two complete rows.
static int table[][2] = {1, 2, 3, 4, 5};

int main(void) {
    if (sizeof table != 6 * sizeof(int)) return 1;
    return table[1][1] != 4 || table[2][0] != 5 || table[2][1];
}
