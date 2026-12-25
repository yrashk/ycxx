// N3096 6.2.1. The first bound sees the outer typedef, the second sees the new one.
typedef int Row[2];
int main(void) {
    {
        typedef int Row[sizeof(Row) / sizeof(int) + 1], Copy[sizeof(Row) / sizeof(int)];
        Row a = {1, 2, 3};
        Copy b = {};
        if (sizeof a != 3 * sizeof(int) || sizeof b != sizeof a) return 1;
        b[2] = a[2];
        if (b[2] != 3) return 2;
    }
    Row restored = {5, 7};
    return sizeof restored != 2 * sizeof(int) || restored[1] != 7;
}
