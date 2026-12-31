// N3096 6.3.1.1, 6.5.1.1 and 6.5.16.1. Unary plus promotes both one-bit fields.
// EXIT: 0
struct Flags {
    bool active : 1;
    unsigned int bit : 1;
};

int classify(struct Flags *p) {
    if (!_Generic(p->active, bool: 1, default: 0)) return 1;
    if (!_Generic((p->active = 42), bool: 1, default: 0)) return 2;
    if (!_Generic(+p->active, int: 1, default: 0)) return 3;
    if (!_Generic(+p->bit, int: 1, default: 0)) return 4;
    return 0;
}

int main(void) {
    // Controlling expressions do not evaluate the access or assignment.
    return classify(0);
}
