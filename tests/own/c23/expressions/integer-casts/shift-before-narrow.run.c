// N3220 6.3.1.3p2, 6.5.5 and 6.5.8. On LP64, narrowing first leaves only 0x1234.
static int check(unsigned long word) {
    unsigned int middle = (unsigned int)(word >> 16);
    if (middle != 0xdef01234u)
        return 1;
    return 0;
}

int main(void) {
    return check(0x9abcdef012345678UL);
}
