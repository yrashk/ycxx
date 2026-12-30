#include "api.h"

static int expected;
static int records;
static int arrays;

int inspect(const struct Pair *source, const Pair *saved, struct Pair *copy) {
    if (source == saved || source == copy || saved == copy) return 1;
    if (source->left != expected || source->right != -17) return 2;
    if (saved->left != expected || saved->right != -17) return 3;
    if (copy->left != 43 || copy->right != -17) return 4;
    copy->right = 59;
    ++records;
    return 0;
}

int inspect_rows(const struct Pair *fixed, const Pair *inferred) {
    if (fixed[0].left != 7 || fixed[0].right != 11) return 1;
    if (fixed[1].left != 13 || fixed[1].right) return 2;
    if (fixed[2].left || fixed[2].right) return 3;
    if (inferred[0].left || inferred[0].right) return 4;
    if (inferred[1].left != 19 || inferred[1].right != -23) return 5;
    ++arrays;
    return 0;
}

static int check(void) {
    expected = -71;
    if (exercise(expected)) return 1;
    expected = 83;
    if (exercise(expected)) return 2;
    return records != 2 || arrays != 2;
}
