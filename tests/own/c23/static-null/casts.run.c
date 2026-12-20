// N3096 6.3.2.3 and 6.6. Compatible typed null pointers can initialize static objects.
typedef short *Handle;
Handle slot = (short *)0;
static const short *view = {(short *)nullptr};
static const void *opaque = (const void *)0;

int main(void) {
    static short *p = (short *)(void *)0;
    static const short *q = {(const short *)(3 - 3),};
    if (slot != nullptr || view != 0 || opaque != nullptr) return 1;
    return p != nullptr || q != nullptr;
}
