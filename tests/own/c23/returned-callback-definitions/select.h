int twice(int n) { return n + n; }

int (*pick(int enabled))(int value)
{
    if (enabled) return twice;
    return nullptr;
}

int (*zero(void))(int)
{
    return 0;
}
