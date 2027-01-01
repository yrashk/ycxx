int scalar_signed(int value)
{
    int score = 7;
    while (value) {
        score = 11;
        value = 0;
    }
    return score;
}

unsigned long scalar_wide(unsigned long value, unsigned long seed)
{
    unsigned int lane = seed;
    for (lane = seed; value; lane = lane + 3U)
        value = 0UL;
    return lane;
}

int scalar_narrow(int seed)
{
    unsigned int lane = seed;
    if (lane)
        return 29;
    return 31;
}

unsigned long scalar_pointer(const unsigned char *bytes, unsigned long score)
{
    if (!bytes)
        return 19UL;
    return score;
}

int scalar_logical(int first, int second)
{
    return first && second;
}

int scalar_logical_size(int first, int second)
{
    return sizeof(first && second);
}
