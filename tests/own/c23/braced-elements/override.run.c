// N3096 6.7.10. A later empty initializer replaces an earlier nonzero value.
static int row[] = {[1] = {3}, {5}, {7}, [1] = {}, {11}};

int main(void) {
    if (sizeof row != 4 * sizeof(int)) return 1;
    return row[0] || row[1] || row[2] != 11 || row[3] != 7;
}
