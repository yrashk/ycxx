// N3096 6.3.2.1 and 6.7.10. Each literal initializes a separate writable slot.
static const char *names[] = {"one", "two"};

int main(void) {
    if (sizeof names != 2 * sizeof(const char *)) return 1;
    if (names[1][0] != 't' || names[1][3]) return 2;
    names[1] = names[0];
    return names[1][2] != 'e';
}
