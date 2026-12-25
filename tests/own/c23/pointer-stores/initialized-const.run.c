// N3096 6.7.10p12 and 6.5.9. A const pointer may be initialized.
int main(void) {
    int *const fixed = nullptr;
    const int *view = 0;
    if (fixed != 0)
        return 1;
    if (nullptr != view)
        return 2;
    return 0;
}
