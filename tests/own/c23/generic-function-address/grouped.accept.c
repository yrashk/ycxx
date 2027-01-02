// N3096 6.3.2.1, 6.5.1.1 and 6.5.3.2. Grouping preserves the function designator.
int f(int);
static_assert(_Generic(((&f)), int (*)(int): 1, default: 0));
static_assert(_Generic(&((f)), int (*)(int): 1, default: 0));
static_assert(_Generic(f, int (*)(int): 1, default: 0));
