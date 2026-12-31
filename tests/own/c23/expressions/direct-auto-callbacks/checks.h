static int calls;

int increment(int n)
{
    ++calls;
    return n + 5;
}

int reflect(int n)
{
    ++calls;
    return 31 - n;
}

static int double_value(int n)
{
    ++calls;
    return 2 * n;
}

int check(void)
{
    if (direct(-8) != -3 || calls != 1)
        return 1;
    if (replace(double_value, 9) != 26 || calls != 4)
        return 2;
    if (shadow(double_value, 7) != 38 || calls != 7)
        return 3;
    if (shadow(reflect, 13) != 8 || calls != 10)
        return 4;
    return replace(increment, -3) != 34 || calls != 13;
}
