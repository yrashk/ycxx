// N3220 §6.7.11p7. An inferred extent still requires nonnegative indices.
void invalid(void) {
    int data[] = {[-1] = 7}; //! error@3:20
}
