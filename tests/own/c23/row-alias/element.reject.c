// N3096 6.5.16. A const row contains const elements.
typedef int Row[2];
void change(const Row *p) {
    p[0][1] = 4; //! error
}
