// [lex.string], [conv.array]. The terminator follows the concatenated units.
static int inspect(const char *p) {
    if (p[0] != 'Q')
        return 1;
    if (p[1] != 0)
        return 2;
    if ((p[2] & 255) != 255)
        return 3;
    if (p[3] != 'A')
        return 4;
    if (p[4] != 0)
        return 5;
    return 0;
}

static int first(const char *p) {
    return p[0];
}

int main() {
    if (first("") != 0)
        return 6;
    return inspect("Q\0" "\xff" "A");
}
