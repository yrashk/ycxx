// N3096 §§6.6p3, 6.7.10p5. The initializer evaluates the call.
int next(void);
int read_once(void) {
    static int value = next(); //! error@4:24
    return value;
}
