// N3096 6.5.4. Casting the call result evaluates the operand once.
static int *select_value(int *p, int *calls) {
    ++*calls;
    return p;
}

int main(void) {
    int value = 7;
    int calls = 0;
    unsigned char *bytes = (unsigned char *)select_value(&value, &calls);
    bytes[0] = 11;
    return calls != 1 || ((unsigned char *)&value)[0] != 11;
}
