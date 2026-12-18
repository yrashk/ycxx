// N3220 6.3.2.1, 6.5.3.2, 6.5.16 and 6.7.11p22.
static int read_byte(const unsigned char *p, int i, int size) {
    return i < size ? p[i] : 71;
}

int main(void) {
    const unsigned char bytes[5] = {2, 254, 129};
    if (read_byte(bytes, 1, 5) != 254)
        return 1;
    if (read_byte(bytes + 1, 1, 4) != 129)
        return 2;
    if (read_byte(bytes, 3, 5) != 0)
        return 3;
    if (read_byte(bytes, 4, 5) != 0)
        return 4;
    if (read_byte(bytes, 5, 5) != 71)
        return 5;
    return 0;
}
