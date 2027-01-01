// N3096 6.5.2.3p7.
// EXIT: 0
union Choice { int x; int y; };
union Choice f(void);
int calls;

int main(void)
{
    if (f().x != -19) return 1;
    return calls != 1;
}

union Choice f(void)
{
    union Choice value = { -19 };
    calls = calls + 1;
    return value;
}
