// [dcl.link]. The external slot and the internal C slot are independent.
static int source = 17;

extern "C" {
int *slot;
int *imported = &source;
extern int *published;

int *observe() {
    if (slot != nullptr || published != imported) return nullptr;
    return published;
}
}
