// N3096 6.3.2.1 and 6.7.10. Each literal initializes one pointer element.
int main(void) {
    const char *names[] = {"a\0b", "x" "y", "", nullptr};
    if (sizeof names != 4 * sizeof(const char *)) return 1;
    const char *first = names[0];
    const char *next = names[1];
    if (first[0] != 'a' || first[1] || first[2] != 'b' || first[3]) return 2;
    if (next[0] != 'x' || next[1] != 'y' || next[2]) return 3;
    return *names[2] != 0 || names[3] != nullptr;
}
