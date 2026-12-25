extern "C" int pass_nulls(void);
extern "C" int pass_radices(void);

extern "C" int observe(int first, const void *a, volatile short *b, const char *c, int last) {
    if (a != nullptr || b != nullptr || c != nullptr)
        return -1;
    return first * 2 + last;
}

int main() {
    if (pass_nulls() != 63)
        return 1;
    if (pass_radices() != 87)
        return 2;
    return 0;
}
