// N3220 6.8.6.4p1 and 6.5.2p2.
int main(void) {
    int sum = 0;
    for (int i = 0; i < 3; ++i)
        sum = sum + i;
    return i; //! error
}
