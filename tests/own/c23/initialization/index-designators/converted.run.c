// N3220 §§6.3.1.3, 6.7.11p12,23. Assume eight-bit bytes.
int main(void) {
    unsigned char data[] = {1, [3] = -1, [1] = 2};
    if (sizeof data != 4) return 1;
    if (data[0] != 1 || data[1] != 2) return 2;
    if (data[2] != 0 || data[3] != 255) return 3;
    return 0;
}
