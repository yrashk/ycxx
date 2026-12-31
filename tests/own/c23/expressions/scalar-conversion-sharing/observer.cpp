extern "C" {
int scalar_signed(int);
unsigned long scalar_wide(unsigned long, unsigned long);
int scalar_narrow(int);
unsigned long scalar_pointer(const unsigned char*, unsigned long);
int scalar_logical(int, int);
int scalar_logical_size(int, int);
}

int main()
{
    static_assert(sizeof(unsigned long) > sizeof(unsigned int));
    const unsigned long high = (unsigned long)(~0U) + 1UL;
    const unsigned char byte = 0;
    if (scalar_signed(0) != 7 || scalar_signed(-3) != 11)
        return 1;
    if (scalar_wide(0UL, high + 5UL) != 5UL || scalar_wide(high, high + 5UL) != 8UL)
        return 2;
    if (scalar_narrow(0) != 31 || scalar_narrow(-1) != 29)
        return 3;
    if (scalar_pointer(nullptr, high) != 19UL || scalar_pointer(&byte, high) != high)
        return 4;
    if (scalar_logical(0, -1) != 0 || scalar_logical(-1, 0) != 0 || scalar_logical(-1, 7) != 1)
        return 5;
    if (scalar_logical_size(0, 0) != sizeof(int))
        return 6;
    return 0;
}
