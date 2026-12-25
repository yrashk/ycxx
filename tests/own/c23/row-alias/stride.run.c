// N3096 6.5.6. Advancing a pointer to a qualified row skips every column.
typedef int Row[3];
typedef const Row *Reader;

int last(Reader p) {
    p = p + 1;
    if (sizeof *p != 3 * sizeof(int)) return -1;
    return (*p)[2];
}

int main(void) {
    const int table[2][3] = {{1, 2, 3}, {4, 5, 6}};
    return last(table) != 6;
}
