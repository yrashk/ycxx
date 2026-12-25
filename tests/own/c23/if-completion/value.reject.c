// N3096 6.8.6.4. A void function cannot return an integer.
void check(int flag) {
    if (flag) return 1; //! error
    else return;
}
