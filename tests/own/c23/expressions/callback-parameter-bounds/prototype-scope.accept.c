// N3096 6.2.1, 6.7.6.2–3. An earlier formal shadows the zero
// enumerator only until its prototype ends. Adjustment preserves
// pointer depth and floating element types even for omitted bounds.
enum { n = 0 };
int consume(char, int *);
int slots(int **);
int measure(float *);

int check(void) {
    int (*sized)(char n, int a[sizeof(int) - sizeof n]) = consume;
    int (*indirect)(int *a[]) = slots;
    int (*floating)(float a[]) = measure;
    return n;
}
