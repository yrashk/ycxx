// PEER: observer.cpp
// N3096 6.2.2. One array has internal linkage and the other has external linkage.
static int local[2] = {3, 5};
int observe(void);

int main(void) {
    extern int local[2];
    extern int shared[2];
    if (shared[0] != 11 || local[0] != 3) return 1;
    shared[1] = local[1];
    if (observe() != 5) return 2;
    return shared[0] != 17 || local[0] != 3;
}
