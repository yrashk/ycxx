// N3096 6.3.2.3. Preserve element addresses across pointer conversions.
int main(void) {
    unsigned char data[] = {3, 5, 7};
    void *base = (void *)data;
    const void *middle = (const void *)(data + 1);
    unsigned char *first = base;
    const unsigned char *second = middle;
    if (first != data || second != first + 1) return 1;
    first[1] = 23;
    return *second != 23 || first[2] != 7;
}
