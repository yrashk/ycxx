// N3096 6.5.15, 6.5.17 and 6.6p3. Skip evaluation but retain the right operand's type.
static int left = 0 ? 1, 2 : 13;
static int right = 1 ? 17 : (1 / 0, 2);
static int unsigned_arm = (0 ? 1, 2u : -1) < 0;
static int signed_arm = (1 ? -1 : (1u, 2)) < 0;

int main(void) {
    if (left != 13 || right != 17) return 1;
    if (unsigned_arm != 0 || signed_arm != 1) return 2;
    return 0;
}
