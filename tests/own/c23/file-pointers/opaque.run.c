// N3096 6.3.2.3 and 6.9.2. A void pointer can preserve the original address.
void *opaque;
static const void *view;
static long number;

static void update(void) {
    long *p = opaque;
    *p = 42;
}

int main(void) {
    if (opaque || view) return 1;
    opaque = &number;
    view = opaque;
    update();
    const long *readback = view;
    if (readback != &number || *readback != 42) return 2;
    opaque = 0;
    return opaque != nullptr || view != &number;
}
