unsigned long lookup_other(unsigned long index)
{
    static const unsigned int table[5] = {-1, 0x100000008UL & 0xFFFFFFFFUL,};
    return table[index];
}
