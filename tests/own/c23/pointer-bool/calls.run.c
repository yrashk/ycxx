// N3096 6.3.1.2, 6.5.2.2 and 6.8.6.4. Convert at both call boundaries.
static int encode(bool first, bool second) {
    return first + 2 * second;
}

static bool present(const void *p) {
    return p;
}

static bool missing(void) {
    return nullptr;
}

int main(void) {
    int zero = 0;
    const int *p = &zero;
    const void *q = p;
    if (encode(p, nullptr) != 1) return 1;
    if (encode(nullptr, q) != 2) return 2;
    if (present(q) != 1 || present(nullptr) != 0) return 3;
    if (missing() != 0) return 4;
    return 0;
}
