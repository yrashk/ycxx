// N3096 6.4.5, 6.5.6 and 6.6. Inspect bytes without relying on literal identity.
static const char *suffix = "a\0" "bc" + (1 + 1);
const char *term = &"xyz"[3];

int main(void) {
    if (suffix[0] != 'b' || suffix[1] != 'c' || suffix[2]) return 1;
    return *term != 0 || *(term - 1) != 'z';
}
