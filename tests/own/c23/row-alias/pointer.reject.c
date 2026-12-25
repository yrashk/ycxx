// N3096 6.5.16. The const alias prevents pointer reassignment.
typedef int (*View)[2];
void advance(const View p) {
    p = p + 1; //! error
}
