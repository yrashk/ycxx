// N3096 6.3.1.8, 6.5.5 and 6.5.16.2.
// N3220 6.3.1.8, 6.5.6 and 6.5.17.3.
// EXIT: 0

int scalar_compound_signed(int trips, int value, int total)
{
    while (trips) {
        value *= 3;
        total = total * 2 + value;
        value /= 5;
        total = total * 2 + value;
        value %= 4;
        total = total * 2 + value;
        value -= 4;
        total = total * 2 + value;
        value &= 14;
        total = total * 2 + value;
        value ^= 3;
        total = total * 2 + value;
        value |= 2;
        total = total * 2 + value;
        trips = trips - 1;
    }
    return total;
}

unsigned long scalar_compound_unsigned(unsigned long trips, unsigned long seed, unsigned long sum)
{
    unsigned int item = seed;
    for (; trips; --trips) {
        item *= 3UL;
        sum = sum * 2UL + item;
        item /= 5UL;
        sum = sum * 2UL + item;
        item %= 4UL;
        sum = sum * 2UL + item;
        item -= 4UL;
        sum = sum * 2UL + item;
        item &= 14UL;
        sum = sum * 2UL + item;
        item ^= 3UL;
        sum = sum * 2UL + item;
        item |= 2UL;
        sum = sum * 2UL + item;
    }
    return sum;
}

unsigned long scalar_compound_quotient(unsigned long trips, unsigned long seed, unsigned long divisor)
{
    unsigned int quotient = seed;
    for (; trips; --trips)
        quotient /= divisor;
    return quotient;
}

unsigned long scalar_compound_remainder(unsigned long trips, unsigned long seed, unsigned long divisor)
{
    unsigned int residue = seed;
    while (trips) {
        residue %= divisor;
        trips = trips - 1UL;
    }
    return residue;
}

int main(void)
{
    unsigned long high = 4294967296UL;

    if (scalar_compound_signed(0, -11, 5) != 5)
        return 1;
    if (scalar_compound_signed(1, -11, 5) != -1675)
        return 2;
    if (scalar_compound_signed(2, -11, 5) != -211983)
        return 3;
    if (scalar_compound_unsigned(0UL, high + 10UL, 5UL) != 5UL)
        return 4;
    if (scalar_compound_unsigned(1UL, high + 10UL, 5UL) != 34359741233UL)
        return 5;
    if (scalar_compound_unsigned(2UL, high + 10UL, 5UL) != 4432406619445UL)
        return 6;
    if (scalar_compound_quotient(0UL, high + 9UL, high + 2UL) != 9UL)
        return 7;
    if (scalar_compound_quotient(1UL, high + 9UL, high + 2UL) != 0UL)
        return 8;
    if (scalar_compound_remainder(1UL, high + 9UL, high + 2UL) != 9UL)
        return 9;
    return 0;
}
