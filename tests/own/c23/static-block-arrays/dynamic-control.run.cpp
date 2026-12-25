// [stmt.dcl]. Only the first call initializes the array from its argument.
static int take(int seed) {
    static int row[2] = {1, seed};
    return row[1]++;
}

int main() {
    if (take(7) != 7) return 1;
    return take(99) != 8;
}
