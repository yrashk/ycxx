// N3220 6.7.1p5 and 6.7.7.4p14. The parameter types must still agree.
int sample(int) __attribute__((nothrow));
int sample(long); //! error:5
