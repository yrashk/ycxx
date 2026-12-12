int main(void) {
    _Atomic unsigned int source = 24U;
    _Atomic(unsigned int) snapshot = source;
    _Atomic unsigned int *view = &source;

    source += 3U;
    unsigned int previous = snapshot++;
    if (previous != 24U || snapshot != 25U)
        return 1;
    if (*view != 27U)
        return 2;
    source = snapshot;
    return *view != 25U;
}
