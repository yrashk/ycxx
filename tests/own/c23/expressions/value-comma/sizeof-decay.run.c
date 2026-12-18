// N3220 6.3.2.1p3, 6.5.4.4 and 6.5.18. Only the inner comma causes array decay.
static int touch(int *p) {
    p[0] = 9;
    return 1;
}

int main(void) {
    int data[] = {1, 2, 3};
    unsigned char byte = 7;
    if (sizeof(touch(data), data) != sizeof(int *))
        return 1;
    if (sizeof(touch(data), byte) != 1)
        return 2;
    if (data[0] != 1)
        return 3;
    return 0;
}
