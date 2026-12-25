// N3096 6.2.4. Initialization occurs once, so every subsequent call sees the last store.
static int value;

static int *replace(int *input) {
    static int *saved = {((void *)0),};
    int *old = saved;
    saved = input;
    return old;
}

int main(void) {
    if (replace(&value) != nullptr) return 1;
    int *previous = replace(nullptr);
    if (previous != &value) return 2;
    *previous = 19;
    return replace(&value) != 0 || value != 19;
}
