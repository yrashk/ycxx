// N3096 6.5.2.2 and 6.8.3. Discard the result of each call but keep its effects.
static void reset(int *p) {
    *p = 7;
}

static int *advance(int *p) {
    *p += 1;
    return p + 1;
}

int main(void) {
    int data[2] = {};
    reset(data);
    advance(data);
    if (data[0] != 8) return 1;
    advance(data)[0] = 42;
    return data[0] != 9 || data[1] != 42;
}
