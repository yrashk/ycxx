// N3096 6.5.15. Evaluate the condition once and call just the chosen function.
static void add(int *p, int amount) {
    *p += amount;
}

int main(void) {
    int test = 0;
    int left = 0;
    int right = 0;
    test++ ? add(&left, 3) : add(&right, 5);
    if (test != 1 || left != 0 || right != 5) return 1;
    test++ ? add(&left, 7) : add(&right, 11);
    return test != 2 || left != 7 || right != 5;
}
