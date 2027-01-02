// N3096 6.2.1 and 6.2.2. Neither declaration is visible to the other caller.
// PEER: block-provider.c
// EXIT: 0
int before(void)
{
    int advance(void);
    return advance();
}

int after(void)
{
    int advance();
    return advance();
}

int main(void)
{
    if (before() != 3) return 1;
    if (after() != 6) return 2;
    return before() != 9;
}
