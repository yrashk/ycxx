// N3096 6.7.3 and 6.9.2. Pointer const and element const act independently.
static int *const fixed;
extern int *const fixed;
const int *view;
static const int *const empty;
static int value;

int main(void) {
    if (fixed || view || empty) return 1;
    view = &value;
    value = 31;
    if (*view != 31) return 2;
    view = nullptr;
    return view != nullptr;
}
