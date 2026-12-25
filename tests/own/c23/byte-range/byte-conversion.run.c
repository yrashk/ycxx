// N3220 6.3.1.3p2 and 6.7.11p12,23. The target unsigned char range is 0 through 255.
static int difference(unsigned char *p, int i) {
    return p[i] - p[0];
}

int main(void) {
    unsigned char bytes[] = {-1, 256, 127};
    if (difference(bytes, 1) != -255)
        return 1;
    if (difference(bytes, 2) != -128)
        return 2;
    return 0;
}
