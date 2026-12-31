int raise_value(int n)
{
    return n + 19;
}

int lower_value(int n)
{
    return n - 37;
}

int check(void)
{
    if (first != raise_value || fixed != lower_value || other != fixed)
        return 1;
    if (last || pending)
        return 2;
    if (apply_first(11) != 30 || apply_fixed(11) != -26)
        return 3;
    last = first;
    first = other;
    pending = fixed;
    if (apply_first(13) != -24 || apply_last(13) != 32 || apply_fixed(13) != -24)
        return 4;
    return pending(17) != -20;
}
