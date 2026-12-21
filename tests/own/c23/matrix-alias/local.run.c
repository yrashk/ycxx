// N3096 6.5.3.4 and 6.7.8. A block alias names the whole automatic array.
int main(void) {
    typedef int Table[2][1 + 2];
    Table local = {{2, 4, 6}, {3, 5, 7}};
    if (sizeof(Table) != 6 * sizeof(int) || sizeof local[0] != 3 * sizeof(int)) return 1;
    local[1][2] += local[0][1];
    return local[1][2] != 11 || local[0][2] != 6;
}
