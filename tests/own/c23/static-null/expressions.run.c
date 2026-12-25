// N3096 6.6 and 6.7.10. Each integer constant expression evaluates to zero.
unsigned int *outside = sizeof(int) - sizeof(int);

int main(void) {
    static unsigned int *plain = (0);
    static unsigned int *computed = {2 * 3 - 6};
    static unsigned int *keyword = (nullptr);
    static void *converted = ((void *)(1 ^ 1));
    if (outside || plain || computed) return 1;
    return keyword != nullptr || converted != nullptr;
}
