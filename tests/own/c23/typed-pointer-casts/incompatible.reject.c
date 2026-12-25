// N3096 6.3.2.3. A typed null pointer is not a null pointer constant.
short *missing(void) {
    return (int *)0; //! error
}
