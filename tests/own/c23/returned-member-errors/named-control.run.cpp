// [expr.ref] and [expr.call].
// EXIT: 0
struct Pair { int x; int y; };
struct Pair f(void)
{
    struct Pair value = { 3, 5 };
    return value;
}

int main(void)
{
    struct Pair named = f();
    int *p = &named.x;
    *p = 17;
    if (named.x != 17) return 1;
    return named.y != 5;
}
