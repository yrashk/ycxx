extern "C" const unsigned limit;

extern "C" int check_limit(const unsigned *p) {
    if (p != &limit) return 1;
    if (limit != 42) return 2;
    return 0;
}
