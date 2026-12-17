// N3220 6.8.1p3 and 6.5.2p2.
int main(void) {
    int count = 1;
    while (count) {
        int next = count - 1;
        count = next;
    }
    return next; //! error
}
