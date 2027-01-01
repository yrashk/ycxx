#ifdef __cplusplus
extern "C" {
#endif
extern struct Range onward;
extern struct Range revised;
extern struct Range sparse;
extern struct Choice alternate;
extern struct Choice restored;
#ifdef __cplusplus
}
#endif

static int matches(const struct Range *p, int code, int low, int high, int tail)
{
    if (p->code != code || p->tail != tail) return 0;
#ifdef __cplusplus
    return p->bounds.low == low && p->bounds.high == high;
#else
    return p->low == low && p->high == high;
#endif
}

int main(void)
{
    if (!matches(&onward, 0, 5, 7, 11)) return 1;
    if (!matches(&revised, 13, 19, 23, 29)) return 2;
    if (!matches(&sparse, 0, 0, 31, 0)) return 3;
    if (alternate.code != 0 || alternate.alias != 41 || alternate.tail != 43) return 4;
    if (restored.code != 47 || restored.value != 59 || restored.tail != 0) return 5;
    return 0;
}
