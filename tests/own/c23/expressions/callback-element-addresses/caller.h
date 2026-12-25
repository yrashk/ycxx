int main(void) {
    struct Row a[4] = {};
    struct Policy policy = {17, matches};
    if (previous(a, 0, matches) || visits != 0) return 1;
    left = a + 2;
    right = a + 1;
    if (!previous(a, 2, matches) || visits != 1) return 2;
    if (previous(a, 1, matches) || visits != 2) return 3;
    left = a;
    right = a + 1;
    if (!via_field(&policy, a + 1, -1) || visits != 3) return 4;
    if (via_field(&policy, a, 1) || visits != 4) return 5;
#ifdef C_PROVIDER
    // In C, & cancels the subscript indirection. The callback compares addresses only.
    left = a + 4;
    right = a + 3;
    if (!previous(a, 4, matches) || visits != 5) return 6;
#endif
    return policy.guard != 17;
}
