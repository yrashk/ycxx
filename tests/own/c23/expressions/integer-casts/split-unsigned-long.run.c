// N3220 6.5.5, 6.5.8, 6.5.11 and 6.7.11.
static int check(unsigned long word) {
    unsigned int low = (unsigned int)(word & 0xffff), high = (unsigned int)(word >> 16);
    if (low != 0x1234u)
        return 1;
    if (high != 0xabcdu)
        return 2;
    return 0;
}

int main(void) {
    return check(0xabcd1234UL);
}
