// N3096 6.2.1. A block synonym temporarily hides the outer array type.
typedef int Pair[2];

int main(void) {
    typedef short Triple[3];
    {
        typedef Triple Pair;
        typedef Triple Pair;
        Pair a = {4, 5, 6};
        if (sizeof a != 3 * sizeof(short) || a[2] != 6) return 1;
    }
    Pair b = {7, 8};
    return sizeof b != 2 * sizeof(int) || b[1] != 8;
}
