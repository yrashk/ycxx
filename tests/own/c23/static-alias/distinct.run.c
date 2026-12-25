// N3096 6.2.4 and 6.7.8. Each declarator defines an independent persistent array.
typedef int Pair[2];

static int visit(int later) {
    static Pair left = {4, 7}, right = {4, 7};
    if (sizeof left != 2 * sizeof(int) || sizeof right != sizeof(Pair)) return 1;
    if (left[1] != 7 || right[0] != 4) return 2;
    if (later) return left[0] != 11 || right[1] != -9;
    if (left[0] != 4 || right[1] != 7) return 3;
    left[0] = 11;
    right[1] = -9;
    return 0;
}

int main(void) {
    if (visit(0)) return 1;
    return visit(1);
}
