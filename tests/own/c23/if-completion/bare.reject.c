// N3096 6.8.6.4. An integer function cannot use a bare return.
int choose(int flag) {
    if (flag) return 1;
    else return; //! error
}
