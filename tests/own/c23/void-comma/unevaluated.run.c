// N3096 6.5.3.4 and 6.5.17. The right operand retains its narrow type.
static void clear(int *p) {
    *p = 0;
}

int main(void) {
    int flag = 1;
    unsigned char byte = 3;
    if (sizeof(clear(&flag), byte) != 1) return 1;
    return flag != 1;
}
