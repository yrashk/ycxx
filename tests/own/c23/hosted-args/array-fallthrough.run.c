// N3096 5.1.2.2.1 and 5.1.2.2.3. Both parameters are modifiable.
int main(int argc, char *argv[]) {
    while (argc > 0) {
        if (*argv == nullptr) return 1;
        ++argv;
        --argc;
    }
    if (*argv != nullptr) return 2;
}
