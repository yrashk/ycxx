// [basic.start.static]. Both pointers initially designate the same object.
static int value = 9;
int *const fixed = {&value};
const int *view = &value;

int main() {
    if (view != fixed || *view != 9) return 1;
    *fixed = 42;
    return *view != 42;
}
