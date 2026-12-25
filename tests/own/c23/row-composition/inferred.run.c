// N3096 6.7.10. Infer only the number of rows and pad the last row.
typedef int Row[3];
const Row table[] = {{1, 2, 3}, {4}};

int main(void) {
    if (sizeof table != 2 * sizeof(Row)) return 1;
    const int *p = table[1];
    return p[0] != 4 || p[1] || p[2];
}
