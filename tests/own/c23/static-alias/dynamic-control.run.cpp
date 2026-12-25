// [stmt.dcl]. Only the first call supplies the initializer.
typedef int Pair[2];
static int take(int seed) {
    static Pair values = {1, seed};
    return values[1]++;
}

int main() {
    if (take(7) != 7) return 1;
    return take(99) != 8;
}
