// N3096 6.5.3.4 and 6.7.7. Grouping determines which type the bound describes.
int main(void) {
    int row[3] = {};
    if (sizeof(int (*)[3]) != sizeof &row) return 1;
    if (sizeof(int *[3]) != 3 * sizeof(int *)) return 2;
    return sizeof(int (*const)[3]) != sizeof &row;
}
