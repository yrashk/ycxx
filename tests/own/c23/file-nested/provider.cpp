// [dcl.link]. Exercise pointer-to-pointer results in both directions.
static int original = 7;
extern "C" {
int *foreign = &original;
extern int **published;
int **address();

int **fetch() {
    return &foreign;
}

int observe() {
    int **p = address();
    if (p != &foreign || published != p || foreign == &original) return -1;
    int old = **p;
    **p = 41;
    return old;
}
}
