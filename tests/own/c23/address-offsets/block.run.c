// N3096 6.2.4, 6.6 and 6.7.10. The initial offset applies once.
static int storage[3] = {4, 5, 6};

static void store(int value) {
    static int *cursor = &storage[1];
    *cursor = value;
    cursor = cursor + 1;
}

int main(void) {
    store(9);
    store(13);
    return storage[0] != 4 || storage[1] != 9 || storage[2] != 13;
}
