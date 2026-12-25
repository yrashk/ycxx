// [basic.start.main]. Reaching the closing brace returns zero.
int main(int argc, char *argv[]) {
    if (argc < 0 || argv[argc] != nullptr) return 1;
    if (argc > 0 && argv[0] == nullptr) return 2;
}
