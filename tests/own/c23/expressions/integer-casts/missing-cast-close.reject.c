// N3220 6.5.5p1.
int missing(int value) {
    return (int value; //! error
} //! error[gcc]@+0:1
