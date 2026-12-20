// N3096 6.2.4. Identically named pointers in separate functions retain different values.
static int left;
static int right;

static int *save_left(int *p) {
    static int *saved;
    int *old = saved;
    saved = p;
    return old;
}

static int *save_right(int *p) {
    static int *saved = {};
    int *old = saved;
    saved = p;
    return old;
}

int main(void) {
    if (save_left(&left)) return 1;
    if (save_right(&right)) return 2;
    if (save_left(nullptr) != &left) return 3;
    if (save_right(nullptr) != &right) return 4;
    return save_left(nullptr) != nullptr;
}
