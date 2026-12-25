// N3096 6.7.10. Branch selection precedes conversion to the element type.
static int check(int pick) {
    int left = 255;
    int right = 7;
    int skipped = 0;
    bool flags[3] = {pick ? ++left : right++, 0 && ++skipped};
    if (!flags[0] || flags[1] || flags[2] || skipped) return 1;
    if (pick) return left != 256 || right != 7;
    return left != 255 || right != 8;
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
