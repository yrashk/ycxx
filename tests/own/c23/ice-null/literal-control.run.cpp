// [conv.ptr]. Integer literals with value zero can initialize pointers.
static int *absent() {
    return 0U;
}

int main() {
    int *p = 0;
    return p != absent() || p != nullptr;
}
