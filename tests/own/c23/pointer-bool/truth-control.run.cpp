// [conv.bool] and [dcl.init]. Direct initialization from nullptr yields false.
static bool present(const void *p) {
    return p;
}

int main() {
    int value = 0;
    const int *p = &value;
    bool flag(nullptr);
    if (flag || present(nullptr)) return 1;
    flag = p;
    return !flag || !present(p);
}
