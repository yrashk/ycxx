// [conv.bool]. Use a typed null pointer while #4178 tracks direct initialization from nullptr.
static bool present(const void *p) {
    return p;
}

int main() {
    int value = 0;
    const int *p = &value;
    bool flag(static_cast<const int *>(nullptr));
    if (flag || present(nullptr)) return 1;
    flag = p;
    return !flag || !present(p);
}
