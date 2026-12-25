// [basic.stc.static]. The pointer retains its new value on the second call.
static int value;
static int *previous(int *p) {
    static int *saved = {};
    int *old = saved;
    saved = p;
    return old;
}

int main() {
    if (previous(&value)) return 1;
    return previous(nullptr) != &value;
}
