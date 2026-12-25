// N3096 6.2.2 and 6.2.7. The file definition follows the first block declaration.
typedef int Row[2];
typedef Row *Link;

static int first(void) {
    extern int (*start)[2];
    return start[0][0];
}

int values[2][2] = {{5, 7}, {11, 13}};
Link start = values;

int main(void) {
    if (first() != 5) return 1;
    start = start + 1;
    return first() != 11;
}
