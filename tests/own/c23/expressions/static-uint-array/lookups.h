typedef unsigned int TableWord;

unsigned long lookup_first(unsigned long index)
{
    static const TableWord table[2 + 3] = {0x89ABCDEFU, 1U << 31, 3U + 4U,};
    return table[index];
}

unsigned long lookup_second(unsigned long index, unsigned long mask)
{
    static const unsigned int table[4] = {11U, 0xFEDCBA98U,};
    return (table[index ^ 1UL] >> 4U) ^ mask;
}

unsigned long lookup_loop(unsigned long index, unsigned long trips, unsigned long total)
{
    static const unsigned int table[4] = {37U, 101U,};
    while (trips) {
        total = total + table[index];
        index = index ^ 1UL;
        trips = trips - 1UL;
    }
    return total;
}
