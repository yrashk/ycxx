// N3096 6.5.2.2 and 6.5.4. Each cast evaluates the nested call once.
static short *next(short *data, int *index) {
    return data + (*index)++;
}

static int read_at(const void *p) {
    const short *value = p;
    return *value;
}

int main(void) {
    short data[] = {17, -9, 6};
    int index = 0;
    if (read_at((void *)next(data, &index)) != 17) return 1;
    if (index != 1) return 2;
    if (read_at((const void *)next(data, &index)) != -9) return 3;
    return index != 2;
}
