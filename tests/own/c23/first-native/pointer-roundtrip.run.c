static int replace(int *slot, int replacement) {
    int previous = *slot;
    *slot = replacement;
    return previous;
}

int main(void) {
    int value = 7;
    void *opaque = &value;
    int *restored = opaque;
    int *empty = 0;

    if (restored != &value)
        return 1;
    if (empty != 0 || empty == restored)
        return 2;
    if (replace(restored, 19) != 7)
        return 3;

    const int *readonly = restored;
    return *readonly == 19 ? 0 : 4;
}
