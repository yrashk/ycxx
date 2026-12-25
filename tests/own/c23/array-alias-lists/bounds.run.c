// N3096 6.2.1. Each completed declarator is visible in later bounds.
typedef int Pair[2], Item, Triple[sizeof(Pair) / sizeof(Item) + 1], *Cursor;

int main(void) {
    typedef Item Small[2], Large[sizeof(Small) / sizeof(Item) + 2];
    Triple first = {1, 3, 7};
    Large second = {11, 13};
    Cursor p = first;
    if (sizeof first != 3 * sizeof(Item) || sizeof second != 4 * sizeof(Item)) return 1;
    second[3] = p[2];
    return second[0] != 11 || second[2] != 0 || second[3] != 7;
}
