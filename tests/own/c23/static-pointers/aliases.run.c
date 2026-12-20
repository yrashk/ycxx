// N3096 6.7.3 and 6.7.8. Const on a pointer typedef qualifies the pointer.
typedef unsigned short *Handle;
static unsigned short value;

static int check(int later) {
    static const Handle fixed;
    static Handle saved;
    static const unsigned short *view = {};
    if (fixed) return 1;
    if (later) {
        if (saved != &value || saved != view) return 2;
        *saved = 513;
        return *view != 513;
    }
    if (saved || view) return 3;
    saved = &value;
    view = saved;
    return 0;
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
