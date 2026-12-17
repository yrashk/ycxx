// [conv.ptr] and [expr.eq]. Both integer zero and nullptr convert to the pointer type.
static int empty(const int *p) {
    return p == nullptr;
}

int main() {
    int value = 13;
    int *p = &value;
    if (empty(p))
        return 1;
    p = nullptr;
    if (!empty(p))
        return 2;
    p = &value;
    p = 0;
    if (p != nullptr)
        return 3;
    return 0;
}
