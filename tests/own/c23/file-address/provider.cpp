// [dcl.link]. Define the target in C++ and inspect the pointer exported by C.
extern "C" {
int supplied = 13;
extern int *published;

int observe() {
    if (published != &supplied) return -1;
    int old = supplied;
    *published = 31;
    return old;
}
}
