// N3096 6.5.3.4p2. Neither operator changes the object in a fixed-size operand.
int main(void) {
    unsigned char byte = 17;
    if (sizeof(byte++) != sizeof(unsigned char))
        return 1;
    if (sizeof(--byte) != sizeof(unsigned char))
        return 2;
    if (byte != 17)
        return 3;
    return 0;
}
