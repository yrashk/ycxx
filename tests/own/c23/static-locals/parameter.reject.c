// N3096 §6.7.10p5. A parameter value is not a constant initializer.
int read_once(int input) {
    static int value = input; //! error@3:24
    return value;
}
