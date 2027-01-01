static int calls;

int inc(int *p)
{
    ++calls;
    return ++*p;
}

int check(void)
{
    int scalar = 13;
    int pair[2] = {23, 47};
    if (fixed(-7) != -6 || calls != 1)
        return 1;
    if (omitted(pair) != 24 || pair[0] != 24 || pair[1] != 47)
        return 2;
    if (local_bound(&scalar) != 14 || scalar != 14)
        return 3;
    if (shadow(&scalar) != 16 || scalar != 16)
        return 4;
    return calls != 5;
}
