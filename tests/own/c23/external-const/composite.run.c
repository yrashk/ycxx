// N3096 6.2.7. An earlier declaration supplies the omitted bound.
extern const long values[4];
const long values[] = {8, -2};
extern const long values[];

int main(void) {
    const long *p = values;
    if (sizeof values != 4 * sizeof(long)) return 1;
    return p[0] != 8 || p[1] != -2 || p[2] || p[3];
}
