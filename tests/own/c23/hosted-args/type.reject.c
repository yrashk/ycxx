// N3096 6.7.10. An argument string cannot initialize an integer pointer.
int main(int argc, char *argv[]) {
    int *p = argv[0]; //! error
    return 0;
}
