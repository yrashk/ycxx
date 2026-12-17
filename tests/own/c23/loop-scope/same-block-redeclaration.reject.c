// N3220 6.2.1p6 and 6.7.1p4.
int main(void) {
    int first = 2, second = first + 1;
    int second = 4; //! error
    return second;
}
