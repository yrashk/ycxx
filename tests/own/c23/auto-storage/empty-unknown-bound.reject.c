// N3096 6.7.10p4. An empty initializer cannot determine an array bound.
// FLAGS: -pedantic-errors
int main(void) {
    int data[] = {}; //! error
    return 0;
}
