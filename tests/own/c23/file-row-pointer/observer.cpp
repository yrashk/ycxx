// [dcl.link]. Advance the shared pointer and update the next row.
extern "C" {
extern int (*cursor)[2];

int advance() {
    int old = cursor[0][1];
    cursor = cursor + 1;
    cursor[0][1] = 23;
    return old;
}
}
