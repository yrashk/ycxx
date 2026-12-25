// [dcl.link]. The C unit has a separate internal array named local.
extern "C" {
int local[2] = {7, 9};
int shared[2] = {11, 13};

int observe() {
    if (local[0] != 7) return -1;
    shared[0] = 17;
    return shared[1];
}
}
