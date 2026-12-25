// N3096 6.2.1, 6.7.6.2 and 6.7.10. The second bound uses the completed first table.
static const int table[] = {3, -4, 2 * 5,};
static const int widths[sizeof table / sizeof table[0]] = {7, 8};

static int read_at(const int *values, int index) {
    return values[index];
}

int main(void) {
    if (sizeof table != 3 * sizeof(int) || sizeof widths != sizeof table) return 1;
    if (table[0] != 3 || read_at(table, 1) != -4 || table[2] != 10) return 2;
    return widths[0] != 7 || widths[1] != 8 || widths[2] != 0;
}
