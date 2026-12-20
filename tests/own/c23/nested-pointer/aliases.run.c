// N3096 6.7.8 and 6.5.3.4. Each star adds one level to the pointer typedef.
typedef short *Entry;

int main(void) {
    short value = 13;
    Entry item = &value;
    Entry *slot = &item;
    const Entry *view = slot;
    if (sizeof slot != sizeof(short **) || sizeof *slot != sizeof(Entry)) return 1;
    if (sizeof **view != sizeof(short)) return 2;
    **view = -7;
    return value != -7 || *slot != &value;
}
