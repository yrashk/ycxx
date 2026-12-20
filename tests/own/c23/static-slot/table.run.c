// N3096 6.3.2.1, 6.5.6 and 6.6. Form offsets into the same static array.
int main(void) {
    static short data[4] = {3, 5, 7, 11};
    static short extra = 13;
    static short *const entries[] = {data, data + 2, &data[3], &extra, data + 4};
    if (*entries[0] != 3 || *entries[1] != 7 || *entries[2] != 11) return 1;
    if (*entries[3] != 13 || entries[4] - entries[0] != 4) return 2;
    *entries[1] = 19;
    return data[2] != 19;
}
