// [dcl.link]. Observe the write through the pointer initialized in C.
extern "C" {
int supplied[3] = {13, 23, 31};

int observe() {
    return supplied[2];
}
}
