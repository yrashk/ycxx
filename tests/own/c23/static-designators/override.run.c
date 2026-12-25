// N3096 6.7.10. Replacement restarts positional initialization at the next index.
static int row[] = {[1] = 2, 3, 5, [1] = 7, 11};

int main(void) {
    if (sizeof row != 4 * sizeof(int)) return 1;
    return row[0] || row[1] != 7 || row[2] != 11 || row[3] != 5;
}
