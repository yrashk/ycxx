// [dcl.link]. The external hidden and the internal C object have independent storage.
extern "C" {
int counter = 13;
int *published = &counter;
int hidden = 5;

int observe() {
    if (hidden != 5) return -1;
    int old = counter;
    counter = 31;
    return old;
}
}
