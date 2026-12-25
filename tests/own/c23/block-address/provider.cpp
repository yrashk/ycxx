// [dcl.link]. Observe the C writes and update both objects from C++.
extern "C" {
int supplied = 5;
int data[2] = {13, 17};

int observe() {
    if (supplied != 23 || data[0] != 31 || data[1] != 17) return 1;
    supplied = 41;
    data[0] = 43;
    return 0;
}
}
