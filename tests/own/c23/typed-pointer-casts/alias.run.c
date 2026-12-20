// N3096 6.5.4 and 6.7.8. Both typedef spellings restore a short pointer.
typedef short Item;
typedef short *Handle;

static Handle restore(void *p) {
    return (Handle)p;
}

int main(void) {
    short data[2] = {3, -7};
    void *base = data;
    Item *p = (Item *)base;
    Handle q = restore(base);
    if (p != q || q[1] != -7) return 1;
    q[0] = -1000;
    return p[0] != -1000 || data[1] != -7;
}
