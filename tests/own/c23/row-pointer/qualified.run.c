// N3096 6.7.3 and 6.7.6.1. A fixed pointer may still designate writable elements.
int main(void) {
    short a[2] = {3, 7};
    short (*const fixed)[2] = &a;
    const short (*view)[2] = fixed;
    (*fixed)[1] = 13;
    return (*view)[1] != 13 || (*view)[0] != 3;
}
