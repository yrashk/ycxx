// N3096 6.2.2, 6.4.5 and 6.7.10. Identical literals initialize separate arrays.
char first[] = "a\0" "z";
static char second[] = {"a\0z",};
extern char second[];

static void change(char *p) {
    p[1] = 'x';
}

int main(void) {
    if (sizeof first != 4 || sizeof second != 4) return 1;
    if (first[0] != 'a' || first[1] || first[2] != 'z' || first[3]) return 2;
    change(first);
    if (second[0] != 'a' || second[1] || second[2] != 'z' || second[3]) return 3;
    second[2] = 'y';
    return first[1] != 'x' || first[2] != 'z' || second[2] != 'y';
}
