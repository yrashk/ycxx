// N3220 6.2.1p4,7, 6.8.1p3 and 6.5.2p2.
int main(void) {
    int i = 0;
    for (; i < 3; i = next) { //! error
        int next = i + 1;
    }
    return i;
}
