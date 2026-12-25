// N3096 6.7.6.3. Each declarator supplies its own result type.
int *first(int *x), fetch(int *x), *second(int *x);

int main(void) {
    int pair[2] = {3, 8};
    *first(pair) = fetch(second(pair));
    return pair[0] != 8 || second(pair) != &pair[1];
}

int *first(int *p) { return p; }
int fetch(int *p) { return *p; }
int *second(int *p) { return p + 1; }
