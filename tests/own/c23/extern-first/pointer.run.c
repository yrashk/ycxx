// N3096 6.2.2 and 6.2.7. A later definition supplies the pointer slot.
typedef int *Link;

static void bind(int *p) {
    extern Link current;
    current = p;
}

static int load(void) {
    extern int *current;
    return *current;
}

int *current;

int main(void) {
    int n = 13;
    if (current != nullptr) return 1;
    bind(&n);
    if (load() != 13) return 2;
    current = nullptr;
    return 0;
}
