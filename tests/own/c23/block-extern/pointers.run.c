// N3096 6.2.7. A pointer typedef and a written pointer can name the same object.
typedef int *Handle;
static int value;
static Handle slot;
const int *view;
int *const fixed = &value;

static void bind(void) {
    extern int value, *slot;
    extern Handle slot;
    extern const int *view;
    extern int *const fixed;
    slot = fixed;
    view = &value;
    *slot = 29;
}

int main(void) {
    if (view || slot) return 1;
    bind();
    if (slot != fixed || view != &value) return 2;
    return value != 29 || *view != 29;
}
