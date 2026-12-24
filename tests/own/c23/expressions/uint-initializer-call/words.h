typedef unsigned int Word;
enum { Flag = 64, ForcedHigh = 9 };

unsigned int word_provider(int first, int second, int mode);

int inspect_word(int left, int right, int mode)
{
    Word flags = Flag | word_provider(right, left, mode);
    if (flags >> 31)
        return 23;
    return 3;
}

unsigned long widen_word(void)
{
    Word flags = Flag | (word_provider(5, 11, ForcedHigh) ^ 2U);
    return flags;
}
