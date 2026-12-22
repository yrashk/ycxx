// [dcl.link]. Check all five slots before using either output pointer.
static unsigned char output;
static unsigned long size;
static const unsigned char source = 31;
extern "C" int relay(unsigned char *, unsigned long *, const unsigned char *, unsigned long, int);

extern "C" int process(unsigned char *out, unsigned long *length, const unsigned char *input,
                       unsigned long count, int level) {
    if (level == -17 && count == 0x100000005UL && !out && !length && !input) return 19;
    if (level != -23 || count != 0x8000000000000009UL) return 1;
    if (out != &output || length != &size || input != &source) return 2;
    *out = *input + 11;
    *length = count + 2;
    return -37;
}

int main() {
    if (relay(nullptr, nullptr, nullptr, 0x100000005UL, -17) != 19) return 1;
    if (relay(&output, &size, &source, 0x8000000000000009UL, -23) != -37) return 2;
    if (output != 42 || size != 0x800000000000000BUL) return 3;
    return 0;
}
