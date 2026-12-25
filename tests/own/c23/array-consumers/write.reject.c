// N3096 6.5.16p2 and 6.7.3p10. The adjusted parameter points to const elements.
typedef int Row[3];
void set(const Row values) {
    values[1] = 42; //! error
}
