// [dcl.ptr]. A pointer to a const pointer still permits writes to the integer.
int value = 11;
int *slot = &value;
int *const *saved = &slot;

int *const *view() {
    return saved;
}

int main() {
    **view() = 31;
    return value != 31 || view() != &slot;
}
