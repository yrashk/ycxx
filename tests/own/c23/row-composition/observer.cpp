// [dcl.link]. Read and write the C definition through its explicit dimensions.
extern "C" {
extern int data[3][2];

int update() {
    data[1][0] = 11;
    return data[2][1];
}
}
