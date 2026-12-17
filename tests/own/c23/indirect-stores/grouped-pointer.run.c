// N3096 6.5.3.2p4 and 6.5.16.1. Pointer addition selects a different destination.
static int update(int *p, int offset) {
    *(p + offset) = 31;
    return (*(p + offset)) = 2 * p[offset];
}

int main(void) {
    int data[] = {7, 9};
    if (update(data, 1) != 62)
        return 1;
    if (data[0] != 7 || data[1] != 62)
        return 2;
    return 0;
}
