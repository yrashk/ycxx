// PEER: provider.cpp
// N3096 6.6 and 6.7.6.3. The C definition takes the address of an external pointer.
extern int *foreign;
int **published = &foreign;
int **fetch(void);
int observe(void);
static int local = 23;

int **address(void) {
    return published;
}

int main(void) {
    int **p = fetch();
    if (p != published || **p != 7) return 1;
    *p = &local;
    if (observe() != 23) return 2;
    return local != 41 || foreign != &local;
}
