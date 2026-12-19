// N3096 6.5.15p3 and 6.8.3. Discarding the result cannot make 1 a null pointer constant.
void check(int *p) {
    1 ? p : 1; //! error:7
}
