// N3096 6.3.2.1, 6.4.5 and 6.7.10. Each literal decays to a pointer.
int main(void) {
    const char *words[] = {"ab" "c", "xy"};
    const char *second = words[1];
    const char *first = words[0];
    if (sizeof words != 2 * sizeof(const char *)) return 1;
    return first[2] != 'c' || first[3] || second[0] != 'x';
}
