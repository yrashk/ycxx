#include "api.h"

int exercise(int seed) {
    const struct Pair source = {seed, -17};
    const struct Pair saved = source;
    struct Pair copy = saved;
    if (copy.left != seed || copy.right != -17) return 1;
    copy.left = 43;
    if (inspect(&source, &saved, &copy)) return 2;
    if (source.left != seed || saved.right != -17 || copy.right != 59) return 3;

    const struct Pair fixed[3] = {{7, 11}, {13}};
    const Entry inferred[] = {{}, {19, -23}};
    if (inspect_rows(fixed, inferred)) return 4;
    copy = source;
    return copy.left != seed || copy.right != -17;
}
