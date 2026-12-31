static int calls;

int initial(int n)
{
    ++calls;
    return n + 13;
}

int alternate(int n)
{
    ++calls;
    return 3 * n - 7;
}

Hook remote = alternate;

int check(void)
{
    if (direct(11) != 24 || imported(11) != 26 || fixed(11) != 24)
        return 1;
    if (indexed(0, 11) != 27 || indexed(1, 11) != 26 || indexed(2, 11) != 29)
        return 2;
    if (shadow(11) != 39 || calls != 8)
        return 3;

    active = alternate;
    table[1] = alternate;
    remote = initial;
    if (direct(11) != 26 || imported(11) != 24 || fixed(11) != 24)
        return 4;
    if (indexed(1, 11) != 28 || indexed(2, 11) != 29)
        return 5;
    if (shadow(11) != 71 || calls != 15)
        return 6;

    active = initial;
    table[1] = initial;
    return direct(11) != 24 || indexed(1, 11) != 26 || calls != 17;
}
