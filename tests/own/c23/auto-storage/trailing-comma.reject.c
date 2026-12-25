// N3096 6.7p1. The comma requires a following declarator.
int main(void) {
    int first, ; //! error
    return 0;
}
