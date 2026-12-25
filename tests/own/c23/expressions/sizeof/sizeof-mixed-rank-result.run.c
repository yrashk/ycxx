// EXIT: 59
int measure_rank(int value)
{
    return 50 + 8 * (sizeof(value + 1L) == sizeof(long))
        + (sizeof(2U + 1LL) == sizeof(long long) && sizeof(2U + 1LL) - 9 > 0);
}

int main(void)
{
    return measure_rank(5);
}
