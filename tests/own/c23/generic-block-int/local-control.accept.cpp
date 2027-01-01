// [dcl.type.decltype]. Type inspection does not read x.
void check(void)
{
    int x;
    static_assert(__is_same(decltype(x), int));
}
