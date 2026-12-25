// N3096 5.1.2.2.1. The count locates the null pointer after the arguments.
int main(int argc, char **argv) {
    if (argc < 0 || argv[argc] != nullptr) return 1;
    int i = 0;
    while (i < argc) {
        if (argv[i] == nullptr) return 2;
        ++i;
    }
    return 0;
}
