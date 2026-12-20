// [dcl.link]. The exported array is visible here, the internal one is independent.
extern "C" {
extern int public_row[2];
int shared[2] = {19, 0};

int *other() {
    shared[1] = public_row[0];
    return shared;
}
}
