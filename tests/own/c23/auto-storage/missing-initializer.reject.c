// N3096 6.7.10p1. An equals sign requires an initializer.
int main(void) {
    int first, second = ; //! error
    return 0;
}
