// N3096 6.7.3. Preserve qualifications on the pointer and its target.
static const int *choose(const int *const *slot, const int *value) {
    if (slot == nullptr) return nullptr;
    return value;
}

int main(void) {
    int n = 9;
    const int *const p = choose(&p, &n);
    return p != &n;
}
