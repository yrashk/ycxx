// N3096 6.7.3. A const-qualified array typedef gives const elements.
typedef int Pair[2];
void change(void) {
    static const Pair values = {1, 2};
    values[0] = 3; //! error
}
