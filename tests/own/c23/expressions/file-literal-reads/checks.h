#ifndef __cplusplus
extern struct Pair *current;
#endif
static struct Pair fallback = {17, 23};
const struct Pair *external = &fallback;
static int visits;

int same(struct Pair *p)
{
    ++visits;
    return p != current;
}

int main(void)
{
    struct Pair *saved = current;
    if (!saved || direct() != 13 || copied() != 7 || imported() != 23) return 1;
    if (identity() || visits != 1) return 2;
    saved->value = 29;
    if (direct() != 29) return 3;
    current = &fallback;
    external = saved;
    if (direct() != 23 || copied() != 17 || imported() != 29) return 4;
    if (identity() || visits != 2) return 5;
    current = saved;
    if (direct() != 29 || copied() != 7) return 6;
    return 0;
}
