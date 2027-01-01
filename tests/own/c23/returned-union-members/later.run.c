// N3096 6.5.2.3p7.
// EXIT: 0
union Choice { int x; int y; };

union Choice make(void)
{
    union Choice value = { 0 };
    value.y = 29;
    return value;
}

int main(void)
{
    if (make().y != 29) return 1;
    union Choice named = make();
    if (named.y != 29) return 2;
    named.y = -7;
    return named.y != -7;
}
