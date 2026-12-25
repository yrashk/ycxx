// N3220 6.5.4.4p2,4-5. The selected targets have an unsigned size_t of at least int rank.
int main(void) {
    if (sizeof(const unsigned char) != 1)
        return 1;
    if (sizeof(signed char) != sizeof(char))
        return 2;
    if (sizeof(bool) < 1)
        return 3;
    if (sizeof(unsigned short int) != sizeof(short))
        return 4;
    if (sizeof(signed) != sizeof(unsigned int))
        return 5;
    if (sizeof(long int) != sizeof(unsigned long))
        return 6;
    if (sizeof(long long) != sizeof(unsigned long long int))
        return 7;
    if (sizeof(char) - 2 <= 0)
        return 8;
    return 0;
}
